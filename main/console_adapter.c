#include "console_adapter.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "console_adapter";

static void trim_line(char *line)
{
    size_t len = strlen(line);

    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' ||
                       isspace((unsigned char)line[len - 1]))) {
        line[--len] = '\0';
    }

    char *start = line;
    while (*start != '\0' && isspace((unsigned char)*start)) {
        ++start;
    }

    if (start != line) {
        memmove(line, start, strlen(start) + 1);
    }
}

static void lowercase(char *value)
{
    if (value == NULL) {
        return;
    }

    for (char *p = value; *p != '\0'; ++p) {
        *p = (char)tolower((unsigned char)*p);
    }
}

static bool parse_bool(const char *value, bool *out)
{
    if (strcmp(value, "on") == 0 || strcmp(value, "1") == 0 ||
        strcmp(value, "true") == 0) {
        *out = true;
        return true;
    }

    if (strcmp(value, "off") == 0 || strcmp(value, "0") == 0 ||
        strcmp(value, "false") == 0) {
        *out = false;
        return true;
    }

    return false;
}

static bool parse_temp(const char *value, uint8_t *out)
{
    char *end = NULL;
    long temp = strtol(value, &end, 10);

    if (*value == '\0' || *end != '\0' ||
        temp < AC_MIN_TEMP_C || temp > AC_MAX_TEMP_C) {
        return false;
    }

    *out = (uint8_t)temp;
    return true;
}

static bool read_command_line(char *line, size_t line_size)
{
    if (line == NULL || line_size == 0) {
        return false;
    }

    size_t length = 0;

    while (true) {
        int ch = getchar();

        if (ch == EOF) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            line[length] = '\0';
            putchar('\n');
            fflush(stdout);
            return true;
        }

        if (ch == '\b' || ch == 0x7F) {
            if (length > 0) {
                --length;
                fputs("\b \b", stdout);
                fflush(stdout);
            }
            continue;
        }

        if (length + 1 < line_size && isprint((unsigned char)ch)) {
            line[length++] = (char)ch;
            putchar(ch);
            fflush(stdout);
        }
    }
}

static void print_help(void)
{
    puts("");
    puts("Commands:");
    puts("  on | off | send | state | help");
    puts("  mode auto|cool|heat|dry|fan");
    puts("  temp 10..30");
    puts("  fan auto|silent|1|2|3|4|5");
    puts("  set auto|cool|heat|dry|fan 10..30 [auto|silent|1|2|3|4|5]");
    puts("  swing on|off");
    puts("  hswing on|off");
    puts("  econo on|off");
    puts("  powerful on|off");
    puts("  comfort on|off");
    puts("  outdoor_silent on|off");
    puts("  eco_sensing on|off");
    puts("");
}

static void print_state(ac_controller_t *controller)
{
    ac_state_t state;
    ESP_ERROR_CHECK(ac_controller_get_state(controller, &state));

    printf("power=%s mode=%s temp=%u fan=%s swing=%s hswing=%s econo=%s powerful=%s comfort=%s outdoor_silent=%s eco_sensing=%s\n",
           state.power ? "on" : "off",
           ac_mode_to_string(state.mode),
           state.temperature_c,
           ac_fan_to_string(state.fan),
           state.swing_vertical ? "on" : "off",
           state.swing_horizontal ? "on" : "off",
           state.econo ? "on" : "off",
           state.powerful ? "on" : "off",
           state.comfort ? "on" : "off",
           state.outdoor_silent ? "on" : "off",
           state.eco_sensing ? "on" : "off");
}

static void log_send_result(esp_err_t err)
{
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "IR frame sent");
    } else {
        ESP_LOGE(TAG, "Failed to send IR frame: %s", esp_err_to_name(err));
    }
}

static void apply_and_send(ac_controller_t *controller, const ac_state_patch_t *patch)
{
    esp_err_t err = ac_controller_apply(controller, patch, true);
    print_state(controller);
    log_send_result(err);
}

static void handle_command(char *line, ac_controller_t *controller)
{
    char *command = strtok(line, " ");
    char *arg = strtok(NULL, " ");
    char *arg2 = strtok(NULL, " ");
    char *arg3 = strtok(NULL, " ");

    if (command == NULL) {
        return;
    }

    lowercase(command);
    lowercase(arg);
    lowercase(arg2);
    lowercase(arg3);

    ac_state_patch_t patch = {0};

    if (strcmp(command, "help") == 0) {
        print_help();
    } else if (strcmp(command, "state") == 0) {
        print_state(controller);
    } else if (strcmp(command, "send") == 0) {
        log_send_result(ac_controller_send(controller));
    } else if (strcmp(command, "on") == 0) {
        patch.has_power = true;
        patch.power = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "off") == 0) {
        patch.has_power = true;
        patch.power = false;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "mode") == 0 && arg != NULL) {
        if (!ac_mode_from_string(arg, &patch.mode)) {
            puts("Invalid mode");
            return;
        }
        patch.has_mode = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "temp") == 0 && arg != NULL) {
        if (!parse_temp(arg, &patch.temperature_c)) {
            puts("Invalid temp");
            return;
        }
        patch.has_temperature_c = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "fan") == 0 && arg != NULL) {
        if (!ac_fan_from_string(arg, &patch.fan)) {
            puts("Invalid fan");
            return;
        }
        patch.has_fan = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "set") == 0 && arg != NULL && arg2 != NULL) {
        if (!ac_mode_from_string(arg, &patch.mode) || !parse_temp(arg2, &patch.temperature_c)) {
            puts("Invalid set command");
            return;
        }
        patch.has_power = true;
        patch.power = true;
        patch.has_mode = true;
        patch.has_temperature_c = true;
        if (arg3 != NULL) {
            if (!ac_fan_from_string(arg3, &patch.fan)) {
                puts("Invalid fan");
                return;
            }
            patch.has_fan = true;
        }
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "swing") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.swing_vertical)) {
            puts("Invalid swing value");
            return;
        }
        patch.has_swing_vertical = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "hswing") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.swing_horizontal)) {
            puts("Invalid hswing value");
            return;
        }
        patch.has_swing_horizontal = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "econo") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.econo)) {
            puts("Invalid econo value");
            return;
        }
        patch.has_econo = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "powerful") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.powerful)) {
            puts("Invalid powerful value");
            return;
        }
        patch.has_powerful = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "comfort") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.comfort)) {
            puts("Invalid comfort value");
            return;
        }
        patch.has_comfort = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "outdoor_silent") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.outdoor_silent)) {
            puts("Invalid outdoor_silent value");
            return;
        }
        patch.has_outdoor_silent = true;
        apply_and_send(controller, &patch);
    } else if (strcmp(command, "eco_sensing") == 0 && arg != NULL) {
        if (!parse_bool(arg, &patch.eco_sensing)) {
            puts("Invalid eco_sensing value");
            return;
        }
        patch.has_eco_sensing = true;
        apply_and_send(controller, &patch);
    } else {
        puts("Unknown command. Type help.");
    }
}

static void console_task(void *arg)
{
    ac_controller_t *controller = (ac_controller_t *)arg;
    char line[128];

    print_help();
    print_state(controller);

    while (true) {
        printf("> ");
        fflush(stdout);

        if (read_command_line(line, sizeof(line))) {
            trim_line(line);
            handle_command(line, controller);
        }
    }
}

void console_adapter_start(ac_controller_t *controller)
{
    xTaskCreate(console_task, "console_adapter", 4096, controller, 4, NULL);
}
