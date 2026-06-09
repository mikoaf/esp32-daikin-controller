#include "ac_controller.h"

#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

struct ac_controller {
    daikin_ir_handle_t ir;
    ac_state_t state;
    SemaphoreHandle_t lock;
};

static daikin_ir_mode_t to_ir_mode(ac_mode_t mode)
{
    switch (mode) {
    case AC_MODE_AUTO:
        return DAIKIN_IR_MODE_AUTO;
    case AC_MODE_DRY:
        return DAIKIN_IR_MODE_DRY;
    case AC_MODE_HEAT:
        return DAIKIN_IR_MODE_HEAT;
    case AC_MODE_FAN:
        return DAIKIN_IR_MODE_FAN;
    case AC_MODE_COOL:
    default:
        return DAIKIN_IR_MODE_COOL;
    }
}

static daikin_ir_fan_t to_ir_fan(ac_fan_t fan)
{
    switch (fan) {
    case AC_FAN_1:
        return DAIKIN_IR_FAN_1;
    case AC_FAN_2:
        return DAIKIN_IR_FAN_2;
    case AC_FAN_3:
        return DAIKIN_IR_FAN_3;
    case AC_FAN_4:
        return DAIKIN_IR_FAN_4;
    case AC_FAN_5:
        return DAIKIN_IR_FAN_5;
    case AC_FAN_SILENT:
        return DAIKIN_IR_FAN_SILENT;
    case AC_FAN_AUTO:
    default:
        return DAIKIN_IR_FAN_AUTO;
    }
}

static void to_ir_state(const ac_state_t *state, daikin_ir_state_t *ir_state)
{
    daikin_ir_state_default(ir_state);

    ir_state->power = state->power;
    ir_state->mode = to_ir_mode(state->mode);
    ir_state->temperature_c = state->temperature_c;
    ir_state->fan = to_ir_fan(state->fan);
    ir_state->swing_vertical = state->swing_vertical;
    ir_state->swing_horizontal = state->swing_horizontal;
    ir_state->powerful = state->powerful;
    ir_state->outdoor_silent = state->outdoor_silent;
    ir_state->econo = state->econo;
    ir_state->eco_sensing = state->eco_sensing;
    ir_state->comfort = state->comfort;
    ir_state->time_minutes = state->time_minutes;
    ir_state->timer_on = state->timer_on_enabled;
    ir_state->timer_off = state->timer_off_enabled;
    ir_state->timer_on_minutes = state->timer_on_minutes;
    ir_state->timer_off_minutes = state->timer_off_minutes;
}

static esp_err_t send_locked(ac_controller_t *controller)
{
    daikin_ir_state_t ir_state;
    to_ir_state(&controller->state, &ir_state);
    return daikin_ir_send(controller->ir, &ir_state);
}

esp_err_t ac_controller_new(daikin_ir_handle_t ir, ac_controller_t **ret_controller)
{
    if (ir == NULL || ret_controller == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *ret_controller = NULL;

    ac_controller_t *controller = calloc(1, sizeof(*controller));
    if (controller == NULL) {
        return ESP_ERR_NO_MEM;
    }

    controller->lock = xSemaphoreCreateMutex();
    if (controller->lock == NULL) {
        free(controller);
        return ESP_ERR_NO_MEM;
    }

    controller->ir = ir;
    ac_state_default(&controller->state);
    *ret_controller = controller;

    return ESP_OK;
}

void ac_controller_del(ac_controller_t *controller)
{
    if (controller == NULL) {
        return;
    }

    if (controller->lock != NULL) {
        vSemaphoreDelete(controller->lock);
    }

    free(controller);
}

esp_err_t ac_controller_get_state(ac_controller_t *controller, ac_state_t *out_state)
{
    if (controller == NULL || out_state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(controller->lock, portMAX_DELAY);
    *out_state = controller->state;
    xSemaphoreGive(controller->lock);

    return ESP_OK;
}

esp_err_t ac_controller_apply(ac_controller_t *controller,
                              const ac_state_patch_t *patch,
                              bool send_ir)
{
    if (controller == NULL || patch == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(controller->lock, portMAX_DELAY);

    esp_err_t err = ac_state_apply_patch(&controller->state, patch);
    if (err == ESP_OK && send_ir) {
        err = send_locked(controller);
    }

    xSemaphoreGive(controller->lock);
    return err;
}

esp_err_t ac_controller_send(ac_controller_t *controller)
{
    if (controller == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(controller->lock, portMAX_DELAY);
    esp_err_t err = send_locked(controller);
    xSemaphoreGive(controller->lock);

    return err;
}
