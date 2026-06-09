#pragma once

#include "ac_controller.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t web_server_start(ac_controller_t *controller);

#ifdef __cplusplus
}
#endif
