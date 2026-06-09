#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "soc/soc_caps.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAIKIN_IR_FRAME_COUNT 3
#define DAIKIN_IR_FRAME_MAX_BYTES 19

#define DAIKIN_IR_DEFAULT_RESOLUTION_HZ 1000000UL
#define DAIKIN_IR_DEFAULT_CARRIER_HZ 38000UL
#define DAIKIN_IR_DEFAULT_CARRIER_DUTY 0.33f

#define DAIKIN_IR_MIN_TEMP_C 10
#define DAIKIN_IR_MAX_TEMP_C 30

typedef struct daikin_ir_context *daikin_ir_handle_t;

typedef enum {
    DAIKIN_IR_MODE_AUTO = 0x0,
    DAIKIN_IR_MODE_DRY = 0x2,
    DAIKIN_IR_MODE_COOL = 0x3,
    DAIKIN_IR_MODE_HEAT = 0x4,
    DAIKIN_IR_MODE_FAN = 0x6,
} daikin_ir_mode_t;

typedef enum {
    DAIKIN_IR_FAN_1 = 0x3,
    DAIKIN_IR_FAN_2 = 0x4,
    DAIKIN_IR_FAN_3 = 0x5,
    DAIKIN_IR_FAN_4 = 0x6,
    DAIKIN_IR_FAN_5 = 0x7,
    DAIKIN_IR_FAN_AUTO = 0xA,
    DAIKIN_IR_FAN_SILENT = 0xB,
} daikin_ir_fan_t;

typedef struct {
    gpio_num_t gpio_num;
    bool invert_output;
    uint32_t resolution_hz;
    uint32_t carrier_hz;
    float carrier_duty_cycle;
    uint32_t mem_block_symbols;
    uint32_t trans_queue_depth;
} daikin_ir_config_t;

#define DAIKIN_IR_DEFAULT_CONFIG(gpio)                  \
    {                                                   \
        .gpio_num = (gpio),                             \
        .invert_output = false,                         \
        .resolution_hz = DAIKIN_IR_DEFAULT_RESOLUTION_HZ,\
        .carrier_hz = DAIKIN_IR_DEFAULT_CARRIER_HZ,     \
        .carrier_duty_cycle = DAIKIN_IR_DEFAULT_CARRIER_DUTY,\
        .mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL,\
        .trans_queue_depth = 4,                         \
    }

typedef struct {
    bool power;
    daikin_ir_mode_t mode;
    uint8_t temperature_c;
    daikin_ir_fan_t fan;
    bool swing_vertical;
    bool swing_horizontal;
    bool powerful;
    bool outdoor_silent;
    bool econo;
    bool eco_sensing;
    bool comfort;
    uint16_t time_minutes;
    bool timer_on;
    bool timer_off;
    uint16_t timer_on_minutes;
    uint16_t timer_off_minutes;
} daikin_ir_state_t;

typedef struct {
    uint8_t bytes[DAIKIN_IR_FRAME_MAX_BYTES];
    size_t length;
} daikin_ir_frame_t;

typedef struct {
    daikin_ir_frame_t frames[DAIKIN_IR_FRAME_COUNT];
} daikin_ir_frames_t;

void daikin_ir_state_default(daikin_ir_state_t *state);
esp_err_t daikin_ir_new(const daikin_ir_config_t *config, daikin_ir_handle_t *ret_handle);
esp_err_t daikin_ir_del(daikin_ir_handle_t handle);
esp_err_t daikin_ir_build_frames(const daikin_ir_state_t *state, daikin_ir_frames_t *out_frames);
esp_err_t daikin_ir_send(daikin_ir_handle_t handle, const daikin_ir_state_t *state);

const char *daikin_ir_mode_to_string(daikin_ir_mode_t mode);
const char *daikin_ir_fan_to_string(daikin_ir_fan_t fan);

#ifdef __cplusplus
}
#endif
