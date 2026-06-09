#include "ac_state.h"

#include <string.h>

void ac_state_default(ac_state_t *state)
{
    if (state == NULL) {
        return;
    }

    *state = (ac_state_t) {
        .power = true,
        .mode = AC_MODE_COOL,
        .temperature_c = 24,
        .fan = AC_FAN_AUTO,
        .swing_vertical = false,
        .swing_horizontal = false,
        .powerful = false,
        .outdoor_silent = false,
        .econo = false,
        .eco_sensing = false,
        .comfort = false,
        .time_minutes = 0,
        .timer_on_enabled = false,
        .timer_off_enabled = false,
        .timer_on_minutes = 0,
        .timer_off_minutes = 0,
    };
}

static bool valid_mode(ac_mode_t mode)
{
    return mode == AC_MODE_AUTO || mode == AC_MODE_DRY || mode == AC_MODE_COOL ||
           mode == AC_MODE_HEAT || mode == AC_MODE_FAN;
}

static bool valid_fan(ac_fan_t fan)
{
    return fan == AC_FAN_1 || fan == AC_FAN_2 || fan == AC_FAN_3 ||
           fan == AC_FAN_4 || fan == AC_FAN_5 || fan == AC_FAN_AUTO ||
           fan == AC_FAN_SILENT;
}

esp_err_t ac_state_validate(const ac_state_t *state)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!valid_mode(state->mode) || !valid_fan(state->fan)) {
        return ESP_ERR_INVALID_ARG;
    }

    if (state->temperature_c < AC_MIN_TEMP_C || state->temperature_c > AC_MAX_TEMP_C) {
        return ESP_ERR_INVALID_ARG;
    }

    if (state->time_minutes > AC_MAX_DAY_MINUTES ||
        state->timer_on_minutes > AC_MAX_DAY_MINUTES ||
        state->timer_off_minutes > AC_MAX_DAY_MINUTES) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

esp_err_t ac_state_apply_patch(ac_state_t *state, const ac_state_patch_t *patch)
{
    if (state == NULL || patch == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ac_state_t next = *state;

    if (patch->has_power) {
        next.power = patch->power;
    }
    if (patch->has_mode) {
        next.mode = patch->mode;
    }
    if (patch->has_temperature_c) {
        next.temperature_c = patch->temperature_c;
    }
    if (patch->has_fan) {
        next.fan = patch->fan;
    }
    if (patch->has_swing_vertical) {
        next.swing_vertical = patch->swing_vertical;
    }
    if (patch->has_swing_horizontal) {
        next.swing_horizontal = patch->swing_horizontal;
    }
    if (patch->has_powerful) {
        next.powerful = patch->powerful;
    }
    if (patch->has_outdoor_silent) {
        next.outdoor_silent = patch->outdoor_silent;
    }
    if (patch->has_econo) {
        next.econo = patch->econo;
    }
    if (patch->has_eco_sensing) {
        next.eco_sensing = patch->eco_sensing;
    }
    if (patch->has_comfort) {
        next.comfort = patch->comfort;
    }
    if (patch->has_time_minutes) {
        next.time_minutes = patch->time_minutes;
    }
    if (patch->has_timer_on_enabled) {
        next.timer_on_enabled = patch->timer_on_enabled;
    }
    if (patch->has_timer_off_enabled) {
        next.timer_off_enabled = patch->timer_off_enabled;
    }
    if (patch->has_timer_on_minutes) {
        next.timer_on_minutes = patch->timer_on_minutes;
    }
    if (patch->has_timer_off_minutes) {
        next.timer_off_minutes = patch->timer_off_minutes;
    }

    esp_err_t err = ac_state_validate(&next);
    if (err != ESP_OK) {
        return err;
    }

    *state = next;
    return ESP_OK;
}

const char *ac_mode_to_string(ac_mode_t mode)
{
    switch (mode) {
    case AC_MODE_AUTO:
        return "auto";
    case AC_MODE_DRY:
        return "dry";
    case AC_MODE_COOL:
        return "cool";
    case AC_MODE_HEAT:
        return "heat";
    case AC_MODE_FAN:
        return "fan";
    default:
        return "unknown";
    }
}

const char *ac_fan_to_string(ac_fan_t fan)
{
    switch (fan) {
    case AC_FAN_1:
        return "1";
    case AC_FAN_2:
        return "2";
    case AC_FAN_3:
        return "3";
    case AC_FAN_4:
        return "4";
    case AC_FAN_5:
        return "5";
    case AC_FAN_AUTO:
        return "auto";
    case AC_FAN_SILENT:
        return "silent";
    default:
        return "unknown";
    }
}

bool ac_mode_from_string(const char *value, ac_mode_t *mode)
{
    if (value == NULL || mode == NULL) {
        return false;
    }

    if (strcmp(value, "auto") == 0) {
        *mode = AC_MODE_AUTO;
    } else if (strcmp(value, "dry") == 0) {
        *mode = AC_MODE_DRY;
    } else if (strcmp(value, "cool") == 0) {
        *mode = AC_MODE_COOL;
    } else if (strcmp(value, "heat") == 0) {
        *mode = AC_MODE_HEAT;
    } else if (strcmp(value, "fan") == 0) {
        *mode = AC_MODE_FAN;
    } else {
        return false;
    }

    return true;
}

bool ac_fan_from_string(const char *value, ac_fan_t *fan)
{
    if (value == NULL || fan == NULL) {
        return false;
    }

    if (strcmp(value, "auto") == 0) {
        *fan = AC_FAN_AUTO;
    } else if (strcmp(value, "silent") == 0) {
        *fan = AC_FAN_SILENT;
    } else if (strcmp(value, "1") == 0) {
        *fan = AC_FAN_1;
    } else if (strcmp(value, "2") == 0) {
        *fan = AC_FAN_2;
    } else if (strcmp(value, "3") == 0) {
        *fan = AC_FAN_3;
    } else if (strcmp(value, "4") == 0) {
        *fan = AC_FAN_4;
    } else if (strcmp(value, "5") == 0) {
        *fan = AC_FAN_5;
    } else {
        return false;
    }

    return true;
}
