#include "web_server.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "cJSON.h"
#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_log.h"

static const char *TAG = "web_server";

extern const uint8_t webpage_index_html_start[] asm("_binary_index_html_start");
extern const uint8_t webpage_index_html_end[] asm("_binary_index_html_end");
extern const uint8_t webpage_app_css_start[] asm("_binary_app_css_start");
extern const uint8_t webpage_app_css_end[] asm("_binary_app_css_end");
extern const uint8_t webpage_app_js_start[] asm("_binary_app_js_start");
extern const uint8_t webpage_app_js_end[] asm("_binary_app_js_end");

typedef struct {
    ac_controller_t *controller;
} web_context_t;

static web_context_t s_context;

static esp_err_t send_embedded_file(httpd_req_t *req,
                                    const uint8_t *start,
                                    const uint8_t *end,
                                    const char *content_type)
{
    httpd_resp_set_type(req, content_type);
    return httpd_resp_send(req, (const char *)start, end - start);
}

static void add_cors_headers(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET,POST,OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
}

static esp_err_t options_handler(httpd_req_t *req)
{
    add_cors_headers(req);
    return httpd_resp_send(req, NULL, 0);
}

static int minutes_to_json_time(uint16_t minutes, char *buffer, size_t buffer_size)
{
    return snprintf(buffer, buffer_size, "%02u:%02u", minutes / 60, minutes % 60);
}

static esp_err_t state_to_json(const ac_state_t *state, char *buffer, size_t buffer_size)
{
    char time_text[6];
    char timer_on_text[6];
    char timer_off_text[6];

    minutes_to_json_time(state->time_minutes, time_text, sizeof(time_text));
    minutes_to_json_time(state->timer_on_minutes, timer_on_text, sizeof(timer_on_text));
    minutes_to_json_time(state->timer_off_minutes, timer_off_text, sizeof(timer_off_text));

    int written = snprintf(buffer,
                           buffer_size,
                           "{"
                           "\"power\":%s,"
                           "\"mode\":\"%s\","
                           "\"temperature\":%u,"
                           "\"fan\":\"%s\","
                           "\"swingVertical\":%s,"
                           "\"swingHorizontal\":%s,"
                           "\"powerful\":%s,"
                           "\"outdoorSilent\":%s,"
                           "\"econo\":%s,"
                           "\"ecoSensing\":%s,"
                           "\"comfort\":%s,"
                           "\"timeMinutes\":%u,"
                           "\"time\":\"%s\","
                           "\"timerOnEnabled\":%s,"
                           "\"timerOffEnabled\":%s,"
                           "\"timerOnMinutes\":%u,"
                           "\"timerOffMinutes\":%u,"
                           "\"timerOn\":\"%s\","
                           "\"timerOff\":\"%s\""
                           "}",
                           state->power ? "true" : "false",
                           ac_mode_to_string(state->mode),
                           state->temperature_c,
                           ac_fan_to_string(state->fan),
                           state->swing_vertical ? "true" : "false",
                           state->swing_horizontal ? "true" : "false",
                           state->powerful ? "true" : "false",
                           state->outdoor_silent ? "true" : "false",
                           state->econo ? "true" : "false",
                           state->eco_sensing ? "true" : "false",
                           state->comfort ? "true" : "false",
                           state->time_minutes,
                           time_text,
                           state->timer_on_enabled ? "true" : "false",
                           state->timer_off_enabled ? "true" : "false",
                           state->timer_on_minutes,
                           state->timer_off_minutes,
                           timer_on_text,
                           timer_off_text);

    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

static esp_err_t send_state_response(httpd_req_t *req, ac_controller_t *controller)
{
    ac_state_t state;
    esp_err_t err = ac_controller_get_state(controller, &state);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "state read failed: %s", esp_err_to_name(err));
        return err;
    }

    const size_t resp_size = 1536;
    char *response = malloc(resp_size);
    if (response == NULL) {
        ESP_LOGE(TAG, "no memory for response buffer");
        return ESP_ERR_NO_MEM;
    }

    err = state_to_json(&state, response, resp_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "json build failed: %s", esp_err_to_name(err));
        free(response);
        return err;
    }

    add_cors_headers(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t send_err = httpd_resp_sendstr(req, response);
    free(response);
    return send_err;
}

static bool json_get_bool(cJSON *root, const char *key, bool *out)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);

    if (item == NULL) {
        return false;
    }

    if (!cJSON_IsBool(item)) {
        return false;
    }

    *out = cJSON_IsTrue(item);
    return true;
}

static bool json_get_u16(cJSON *root, const char *key, uint16_t min, uint16_t max, uint16_t *out)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);

    if (item == NULL) {
        return false;
    }

    if (!cJSON_IsNumber(item) || item->valuedouble < min || item->valuedouble > max) {
        return false;
    }

    *out = (uint16_t)item->valueint;
    return true;
}

static bool json_get_u8(cJSON *root, const char *key, uint8_t min, uint8_t max, uint8_t *out)
{
    uint16_t value = 0;

    if (!json_get_u16(root, key, min, max, &value)) {
        return false;
    }

    *out = (uint8_t)value;
    return true;
}

static bool json_has_key(cJSON *root, const char *key)
{
    return cJSON_GetObjectItemCaseSensitive(root, key) != NULL;
}

static esp_err_t parse_patch(cJSON *root, ac_state_patch_t *patch, bool *send_ir)
{
    memset(patch, 0, sizeof(*patch));
    *send_ir = true;

    if (json_has_key(root, "send")) {
        if (!json_get_bool(root, "send", send_ir)) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "power")) {
        patch->has_power = json_get_bool(root, "power", &patch->power);
        if (!patch->has_power) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    cJSON *mode = cJSON_GetObjectItemCaseSensitive(root, "mode");
    if (mode != NULL) {
        if (!cJSON_IsString(mode) || !ac_mode_from_string(mode->valuestring, &patch->mode)) {
            return ESP_ERR_INVALID_ARG;
        }
        patch->has_mode = true;
    }

    if (json_has_key(root, "temperature")) {
        patch->has_temperature_c =
            json_get_u8(root, "temperature", AC_MIN_TEMP_C, AC_MAX_TEMP_C, &patch->temperature_c);
        if (!patch->has_temperature_c) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    cJSON *fan = cJSON_GetObjectItemCaseSensitive(root, "fan");
    if (fan != NULL) {
        if (!cJSON_IsString(fan) || !ac_fan_from_string(fan->valuestring, &patch->fan)) {
            return ESP_ERR_INVALID_ARG;
        }
        patch->has_fan = true;
    }

    if (json_has_key(root, "swingVertical")) {
        patch->has_swing_vertical = json_get_bool(root, "swingVertical", &patch->swing_vertical);
        if (!patch->has_swing_vertical) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "swingHorizontal")) {
        patch->has_swing_horizontal = json_get_bool(root, "swingHorizontal", &patch->swing_horizontal);
        if (!patch->has_swing_horizontal) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "powerful")) {
        patch->has_powerful = json_get_bool(root, "powerful", &patch->powerful);
        if (!patch->has_powerful) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "outdoorSilent")) {
        patch->has_outdoor_silent = json_get_bool(root, "outdoorSilent", &patch->outdoor_silent);
        if (!patch->has_outdoor_silent) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "econo")) {
        patch->has_econo = json_get_bool(root, "econo", &patch->econo);
        if (!patch->has_econo) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "ecoSensing")) {
        patch->has_eco_sensing = json_get_bool(root, "ecoSensing", &patch->eco_sensing);
        if (!patch->has_eco_sensing) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "comfort")) {
        patch->has_comfort = json_get_bool(root, "comfort", &patch->comfort);
        if (!patch->has_comfort) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "timeMinutes")) {
        patch->has_time_minutes =
            json_get_u16(root, "timeMinutes", 0, AC_MAX_DAY_MINUTES, &patch->time_minutes);
        if (!patch->has_time_minutes) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "timerOnEnabled")) {
        patch->has_timer_on_enabled =
            json_get_bool(root, "timerOnEnabled", &patch->timer_on_enabled);
        if (!patch->has_timer_on_enabled) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "timerOffEnabled")) {
        patch->has_timer_off_enabled =
            json_get_bool(root, "timerOffEnabled", &patch->timer_off_enabled);
        if (!patch->has_timer_off_enabled) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "timerOnMinutes")) {
        patch->has_timer_on_minutes =
            json_get_u16(root, "timerOnMinutes", 0, AC_MAX_DAY_MINUTES, &patch->timer_on_minutes);
        if (!patch->has_timer_on_minutes) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    if (json_has_key(root, "timerOffMinutes")) {
        patch->has_timer_off_minutes =
            json_get_u16(root, "timerOffMinutes", 0, AC_MAX_DAY_MINUTES, &patch->timer_off_minutes);
        if (!patch->has_timer_off_minutes) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    return ESP_OK;
}

static esp_err_t root_handler(httpd_req_t *req)
{
    return send_embedded_file(req,
                              webpage_index_html_start,
                              webpage_index_html_end,
                              "text/html; charset=utf-8");
}

static esp_err_t css_handler(httpd_req_t *req)
{
    return send_embedded_file(req,
                              webpage_app_css_start,
                              webpage_app_css_end,
                              "text/css; charset=utf-8");
}

static esp_err_t js_handler(httpd_req_t *req)
{
    return send_embedded_file(req,
                              webpage_app_js_start,
                              webpage_app_js_end,
                              "application/javascript; charset=utf-8");
}

static esp_err_t get_state_handler(httpd_req_t *req)
{
    return send_state_response(req, s_context.controller);
}

static esp_err_t send_handler(httpd_req_t *req)
{
    add_cors_headers(req);
    esp_err_t err = ac_controller_send(s_context.controller);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "send failed: %s", esp_err_to_name(err));
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "IR send failed");
    }

    return send_state_response(req, s_context.controller);
}

static esp_err_t update_state_handler(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 1536) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON length");
    }

    char *body = malloc(req->content_len + 1);
    if (body == NULL) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No memory");
    }

    int received = 0;
    while (received < req->content_len) {
        int ret = httpd_req_recv(req, body + received, req->content_len - received);
        if (ret <= 0) {
            free(body);
            return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Receive failed");
        }
        received += ret;
    }
    body[received] = '\0';

    cJSON *root = cJSON_Parse(body);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        free(body);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
    }

    ac_state_patch_t patch;
    bool send_ir = true;
    esp_err_t err = parse_patch(root, &patch, &send_ir);
    cJSON_Delete(root);
    free(body);

    if (err != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid state");
    }

    err = ac_controller_apply(s_context.controller, &patch, send_ir);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "state update failed: %s", esp_err_to_name(err));
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "State update failed");
    }

    return send_state_response(req, s_context.controller);
}

esp_err_t web_server_start(ac_controller_t *controller)
{
    if (controller == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_context.controller = controller;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.uri_match_fn = httpd_uri_match_wildcard;

    httpd_handle_t server = NULL;
    ESP_RETURN_ON_ERROR(httpd_start(&server, &config), TAG, "http server start failed");

    const httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_handler,
    };
    const httpd_uri_t css = {
        .uri = "/app.css",
        .method = HTTP_GET,
        .handler = css_handler,
    };
    const httpd_uri_t js = {
        .uri = "/app.js",
        .method = HTTP_GET,
        .handler = js_handler,
    };
    const httpd_uri_t get_state = {
        .uri = "/api/state",
        .method = HTTP_GET,
        .handler = get_state_handler,
    };
    const httpd_uri_t update_state = {
        .uri = "/api/state",
        .method = HTTP_POST,
        .handler = update_state_handler,
    };
    const httpd_uri_t send = {
        .uri = "/api/send",
        .method = HTTP_POST,
        .handler = send_handler,
    };
    const httpd_uri_t options = {
        .uri = "/api/*",
        .method = HTTP_OPTIONS,
        .handler = options_handler,
    };

    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &root));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &css));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &js));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &get_state));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &update_state));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &send));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &options));

    ESP_LOGI(TAG, "HTTP server started");
    return ESP_OK;
}
