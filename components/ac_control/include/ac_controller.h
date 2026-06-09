#pragma once

#include "ac_state.h"
#include "daikin_ir.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ac_controller ac_controller_t;

esp_err_t ac_controller_new(daikin_ir_handle_t ir, ac_controller_t **ret_controller);
void ac_controller_del(ac_controller_t *controller);

esp_err_t ac_controller_get_state(ac_controller_t *controller, ac_state_t *out_state);
esp_err_t ac_controller_apply(ac_controller_t *controller,
                              const ac_state_patch_t *patch,
                              bool send_ir);
esp_err_t ac_controller_send(ac_controller_t *controller);

#ifdef __cplusplus
}
#endif
