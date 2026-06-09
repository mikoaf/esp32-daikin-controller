#include "ac_controller.h"
#include "console_adapter.h"
#include "daikin_ir.h"
#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "web_server.h"
#include "wifi_manager.h"

static const char *TAG = "daikin_ir_app";

static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }

    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    init_nvs();

    daikin_ir_config_t ir_config = DAIKIN_IR_DEFAULT_CONFIG((gpio_num_t)CONFIG_DAIKIN_IR_TX_GPIO);
#ifdef CONFIG_DAIKIN_IR_INVERT_OUTPUT
    ir_config.invert_output = CONFIG_DAIKIN_IR_INVERT_OUTPUT;
#endif

    daikin_ir_handle_t ir = NULL;
    ESP_ERROR_CHECK(daikin_ir_new(&ir_config, &ir));

    ac_controller_t *controller = NULL;
    ESP_ERROR_CHECK(ac_controller_new(ir, &controller));

    ESP_ERROR_CHECK(wifi_manager_start());
    ESP_ERROR_CHECK(web_server_start(controller));

#ifdef CONFIG_DAIKIN_SERIAL_CLI
    console_adapter_start(controller);
#endif

    ESP_LOGI(TAG, "Daikin IR ready on GPIO %d", CONFIG_DAIKIN_IR_TX_GPIO);
    ESP_LOGI(TAG, "Open http://192.168.4.1 after connecting to WiFi SSID '%s'",
             CONFIG_DAIKIN_WEB_AP_SSID);
}
