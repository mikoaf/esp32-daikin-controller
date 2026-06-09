#include "wifi_manager.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

static const char *TAG = "wifi_manager";

esp_err_t wifi_manager_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_ap();

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));

    wifi_config_t config = {0};
    snprintf((char *)config.ap.ssid, sizeof(config.ap.ssid), "%s", CONFIG_DAIKIN_WEB_AP_SSID);
    snprintf((char *)config.ap.password,
             sizeof(config.ap.password),
             "%s",
             CONFIG_DAIKIN_WEB_AP_PASSWORD);
    config.ap.ssid_len = strlen(CONFIG_DAIKIN_WEB_AP_SSID);
    config.ap.channel = CONFIG_DAIKIN_WEB_AP_CHANNEL;
    config.ap.max_connection = CONFIG_DAIKIN_WEB_AP_MAX_CONN;

    if (strlen(CONFIG_DAIKIN_WEB_AP_PASSWORD) == 0) {
        config.ap.authmode = WIFI_AUTH_OPEN;
    } else {
        config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG,
             "SoftAP started: ssid=%s channel=%d ip=192.168.4.1",
             CONFIG_DAIKIN_WEB_AP_SSID,
             CONFIG_DAIKIN_WEB_AP_CHANNEL);

    return ESP_OK;
}
