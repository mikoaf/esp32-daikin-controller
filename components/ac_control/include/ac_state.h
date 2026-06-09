#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AC_MIN_TEMP_C 10
#define AC_MAX_TEMP_C 30
#define AC_MAX_DAY_MINUTES 1439

typedef enum {
    AC_MODE_AUTO,
    AC_MODE_DRY,
    AC_MODE_COOL,
    AC_MODE_HEAT,
    AC_MODE_FAN,
} ac_mode_t;

typedef enum {
    AC_FAN_1,
    AC_FAN_2,
    AC_FAN_3,
    AC_FAN_4,
    AC_FAN_5,
    AC_FAN_AUTO,
    AC_FAN_SILENT,
} ac_fan_t;

typedef struct {
    bool power;
    ac_mode_t mode;
    uint8_t temperature_c;
    ac_fan_t fan;
    bool swing_vertical;
    bool swing_horizontal;
    bool powerful;
    bool outdoor_silent;
    bool econo;
    bool eco_sensing;
    bool comfort;
    uint16_t time_minutes;
    bool timer_on_enabled;
    bool timer_off_enabled;
    uint16_t timer_on_minutes;
    uint16_t timer_off_minutes;
} ac_state_t;

typedef struct {
    bool has_power;
    bool power;

    bool has_mode;
    ac_mode_t mode;

    bool has_temperature_c;
    uint8_t temperature_c;

    bool has_fan;
    ac_fan_t fan;

    bool has_swing_vertical;
    bool swing_vertical;

    bool has_swing_horizontal;
    bool swing_horizontal;

    bool has_powerful;
    bool powerful;

    bool has_outdoor_silent;
    bool outdoor_silent;

    bool has_econo;
    bool econo;

    bool has_eco_sensing;
    bool eco_sensing;

    bool has_comfort;
    bool comfort;

    bool has_time_minutes;
    uint16_t time_minutes;

    bool has_timer_on_enabled;
    bool timer_on_enabled;

    bool has_timer_off_enabled;
    bool timer_off_enabled;

    bool has_timer_on_minutes;
    uint16_t timer_on_minutes;

    bool has_timer_off_minutes;
    uint16_t timer_off_minutes;
} ac_state_patch_t;

void ac_state_default(ac_state_t *state);
esp_err_t ac_state_validate(const ac_state_t *state);
esp_err_t ac_state_apply_patch(ac_state_t *state, const ac_state_patch_t *patch);

const char *ac_mode_to_string(ac_mode_t mode);
const char *ac_fan_to_string(ac_fan_t fan);
bool ac_mode_from_string(const char *value, ac_mode_t *mode);
bool ac_fan_from_string(const char *value, ac_fan_t *fan);

#ifdef __cplusplus
}
#endif
