#include "daikin_ir.h"

#include <stdlib.h>
#include <string.h>

#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

typedef struct daikin_ir_context {
    rmt_channel_handle_t channel;
    rmt_encoder_handle_t encoder;
    uint32_t resolution_hz;
} daikin_ir_context_t;

enum {
    DAIKIN_IR_HEADER_0 = 0x11,
    DAIKIN_IR_HEADER_1 = 0xDA,
    DAIKIN_IR_HEADER_2 = 0x27,
    DAIKIN_IR_HEADER_3 = 0x00,
    DAIKIN_IR_CODE_COMFORT = 0xC5,
    DAIKIN_IR_CODE_TIME = 0x42,
    DAIKIN_IR_CODE_SETTINGS = 0x00,
    DAIKIN_IR_TIMER_DISABLED = 0x600,
    DAIKIN_IR_SYMBOL_CAPACITY = 220,
    DAIKIN_IR_RMT_MAX_DURATION = 32767,
    DAIKIN_IR_FRAME_GAP_MS = 35,
    DAIKIN_IR_TX_TIMEOUT_MS = 1000,
};

static uint8_t checksum(const uint8_t *data, size_t length)
{
    uint16_t sum = 0;

    for (size_t i = 0; i < length; ++i) {
        sum += data[i];
    }

    return (uint8_t)(sum & 0xFF);
}

static void write_frame_header(uint8_t *frame, uint8_t code)
{
    frame[0] = DAIKIN_IR_HEADER_0;
    frame[1] = DAIKIN_IR_HEADER_1;
    frame[2] = DAIKIN_IR_HEADER_2;
    frame[3] = DAIKIN_IR_HEADER_3;
    frame[4] = code;
}

static bool valid_mode(daikin_ir_mode_t mode)
{
    return mode == DAIKIN_IR_MODE_AUTO || mode == DAIKIN_IR_MODE_DRY ||
           mode == DAIKIN_IR_MODE_COOL || mode == DAIKIN_IR_MODE_HEAT ||
           mode == DAIKIN_IR_MODE_FAN;
}

static bool valid_fan(daikin_ir_fan_t fan)
{
    return fan == DAIKIN_IR_FAN_1 || fan == DAIKIN_IR_FAN_2 ||
           fan == DAIKIN_IR_FAN_3 || fan == DAIKIN_IR_FAN_4 ||
           fan == DAIKIN_IR_FAN_5 || fan == DAIKIN_IR_FAN_AUTO ||
           fan == DAIKIN_IR_FAN_SILENT;
}

static esp_err_t validate_state(const daikin_ir_state_t *state)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!valid_mode(state->mode) || !valid_fan(state->fan)) {
        return ESP_ERR_INVALID_ARG;
    }

    if (state->temperature_c < DAIKIN_IR_MIN_TEMP_C ||
        state->temperature_c > DAIKIN_IR_MAX_TEMP_C) {
        return ESP_ERR_INVALID_ARG;
    }

    if (state->time_minutes > 1439 ||
        state->timer_on_minutes > 0x0FFF ||
        state->timer_off_minutes > 0x0FFF) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

void daikin_ir_state_default(daikin_ir_state_t *state)
{
    if (state == NULL) {
        return;
    }

    *state = (daikin_ir_state_t) {
        .power = true,
        .mode = DAIKIN_IR_MODE_COOL,
        .temperature_c = 24,
        .fan = DAIKIN_IR_FAN_AUTO,
        .swing_vertical = false,
        .swing_horizontal = false,
        .powerful = false,
        .outdoor_silent = false,
        .econo = false,
        .eco_sensing = false,
        .comfort = false,
        .time_minutes = 0,
        .timer_on = false,
        .timer_off = false,
        .timer_on_minutes = DAIKIN_IR_TIMER_DISABLED,
        .timer_off_minutes = DAIKIN_IR_TIMER_DISABLED,
    };
}

esp_err_t daikin_ir_build_frames(const daikin_ir_state_t *state, daikin_ir_frames_t *out_frames)
{
    esp_err_t err = validate_state(state);

    if (err != ESP_OK || out_frames == NULL) {
        return err != ESP_OK ? err : ESP_ERR_INVALID_ARG;
    }

    memset(out_frames, 0, sizeof(*out_frames));

    daikin_ir_frame_t *comfort = &out_frames->frames[0];
    comfort->length = 8;
    write_frame_header(comfort->bytes, DAIKIN_IR_CODE_COMFORT);
    comfort->bytes[5] = 0x00;
    comfort->bytes[6] = state->comfort ? 0x10 : 0x00;
    comfort->bytes[7] = checksum(comfort->bytes, comfort->length - 1);

    daikin_ir_frame_t *time = &out_frames->frames[1];
    time->length = 8;
    write_frame_header(time->bytes, DAIKIN_IR_CODE_TIME);
    time->bytes[5] = (uint8_t)(state->time_minutes & 0xFF);
    time->bytes[6] = (uint8_t)((state->time_minutes >> 8) & 0x0F);
    time->bytes[7] = checksum(time->bytes, time->length - 1);

    daikin_ir_frame_t *settings = &out_frames->frames[2];
    settings->length = 19;
    write_frame_header(settings->bytes, DAIKIN_IR_CODE_SETTINGS);

    const uint8_t encoded_temp_c = (state->mode == DAIKIN_IR_MODE_DRY ||
                                    state->mode == DAIKIN_IR_MODE_FAN)
                                       ? 25
                                       : state->temperature_c;
    const uint8_t temp_x2 = (uint8_t)(encoded_temp_c * 2);
    const uint16_t timer_on = state->timer_on ? state->timer_on_minutes : DAIKIN_IR_TIMER_DISABLED;
    const uint16_t timer_off = state->timer_off ? state->timer_off_minutes : DAIKIN_IR_TIMER_DISABLED;
    const uint32_t timer_bits = ((uint32_t)timer_on & 0x0FFF) |
                                (((uint32_t)timer_off & 0x0FFF) << 12);

    settings->bytes[5] = (uint8_t)((state->mode << 4) |
                                   0x08 |
                                   (state->timer_off ? 0x04 : 0x00) |
                                   (state->timer_on ? 0x02 : 0x00) |
                                   (state->power ? 0x01 : 0x00));
    settings->bytes[6] = temp_x2;
    settings->bytes[7] = 0x00;
    settings->bytes[8] = (uint8_t)((state->fan << 4) |
                                   (state->swing_vertical ? 0x0F : 0x00));
    settings->bytes[9] = state->swing_horizontal ? 0x0F : 0x00;
    settings->bytes[10] = (uint8_t)(timer_bits & 0xFF);
    settings->bytes[11] = (uint8_t)((timer_bits >> 8) & 0xFF);
    settings->bytes[12] = (uint8_t)((timer_bits >> 16) & 0xFF);
    settings->bytes[13] = (uint8_t)((state->powerful ? 0x01 : 0x00) |
                                    (state->outdoor_silent ? 0x20 : 0x00));
    settings->bytes[14] = 0x00;
    settings->bytes[15] = 0xC1;
    settings->bytes[16] = (uint8_t)(0x80 |
                                    (state->eco_sensing ? 0x02 : 0x00) |
                                    (state->econo ? 0x04 : 0x00));
    settings->bytes[17] = 0x00;
    settings->bytes[18] = checksum(settings->bytes, settings->length - 1);

    return ESP_OK;
}

static uint32_t us_to_ticks(uint32_t resolution_hz, uint32_t us)
{
    return (uint32_t)(((uint64_t)us * resolution_hz + 999999ULL) / 1000000ULL);
}

static esp_err_t append_symbol(rmt_symbol_word_t *symbols,
                               size_t capacity,
                               size_t *count,
                               uint8_t level0,
                               uint32_t duration0,
                               uint8_t level1,
                               uint32_t duration1)
{
    if (*count >= capacity || duration0 == 0 || duration1 == 0 ||
        duration0 > DAIKIN_IR_RMT_MAX_DURATION ||
        duration1 > DAIKIN_IR_RMT_MAX_DURATION) {
        return ESP_ERR_INVALID_SIZE;
    }

    symbols[*count] = (rmt_symbol_word_t) {
        .level0 = level0,
        .duration0 = duration0,
        .level1 = level1,
        .duration1 = duration1,
    };
    ++(*count);

    return ESP_OK;
}

static esp_err_t append_low_space(rmt_symbol_word_t *symbols,
                                  size_t capacity,
                                  size_t *count,
                                  uint32_t ticks)
{
    while (ticks > 0) {
        uint32_t duration0 = ticks > DAIKIN_IR_RMT_MAX_DURATION
                                 ? DAIKIN_IR_RMT_MAX_DURATION
                                 : ticks;
        ticks -= duration0;

        uint32_t duration1 = ticks > DAIKIN_IR_RMT_MAX_DURATION
                                 ? DAIKIN_IR_RMT_MAX_DURATION
                                 : ticks;
        if (duration1 == 0) {
            duration1 = 1;
        } else {
            ticks -= duration1;
        }

        esp_err_t err = append_symbol(symbols, capacity, count, 0, duration0, 0, duration1);
        if (err != ESP_OK) {
            return err;
        }
    }

    return ESP_OK;
}

static esp_err_t append_mark_space(rmt_symbol_word_t *symbols,
                                   size_t capacity,
                                   size_t *count,
                                   uint32_t resolution_hz,
                                   uint32_t mark_us,
                                   uint32_t space_us)
{
    uint32_t mark_ticks = us_to_ticks(resolution_hz, mark_us);
    uint32_t space_ticks = us_to_ticks(resolution_hz, space_us);
    uint32_t first_space = space_ticks > DAIKIN_IR_RMT_MAX_DURATION
                               ? DAIKIN_IR_RMT_MAX_DURATION
                               : space_ticks;

    esp_err_t err = append_symbol(symbols, capacity, count, 1, mark_ticks, 0, first_space);
    if (err != ESP_OK) {
        return err;
    }

    if (space_ticks > first_space) {
        return append_low_space(symbols, capacity, count, space_ticks - first_space);
    }

    return ESP_OK;
}

static esp_err_t append_bit(rmt_symbol_word_t *symbols,
                            size_t capacity,
                            size_t *count,
                            uint32_t resolution_hz,
                            bool bit)
{
    return append_mark_space(symbols, capacity, count, resolution_hz, 450, bit ? 1286 : 420);
}

static esp_err_t append_frame(rmt_symbol_word_t *symbols,
                              size_t capacity,
                              size_t *count,
                              uint32_t resolution_hz,
                              const daikin_ir_frame_t *frame,
                              uint32_t tail_space_us)
{
    esp_err_t err = append_mark_space(symbols, capacity, count, resolution_hz, 3500, 1700);
    if (err != ESP_OK) {
        return err;
    }

    for (size_t byte_i = 0; byte_i < frame->length; ++byte_i) {
        uint8_t value = frame->bytes[byte_i];

        for (uint8_t bit_i = 0; bit_i < 8; ++bit_i) {
            err = append_bit(symbols, capacity, count, resolution_hz, (value >> bit_i) & 0x01);
            if (err != ESP_OK) {
                return err;
            }
        }
    }

    return append_mark_space(symbols,
                             capacity,
                             count,
                             resolution_hz,
                             450,
                             tail_space_us);
}

static esp_err_t build_preamble_symbols(uint32_t resolution_hz,
                                        rmt_symbol_word_t *symbols,
                                        size_t capacity,
                                        size_t *out_count)
{
    esp_err_t err = ESP_OK;
    size_t count = 0;

    for (int i = 0; i < 5; ++i) {
        err = append_bit(symbols, capacity, &count, resolution_hz, false);
        if (err != ESP_OK) {
            return err;
        }
    }

    err = append_mark_space(symbols, capacity, &count, resolution_hz, 450, 25000);
    if (err != ESP_OK) {
        return err;
    }

    *out_count = count;
    return ESP_OK;
}

static esp_err_t build_frame_symbols(const daikin_ir_frame_t *frame,
                                     uint32_t resolution_hz,
                                     rmt_symbol_word_t *symbols,
                                     size_t capacity,
                                     size_t *out_count)
{
    size_t count = 0;
    esp_err_t err = append_frame(symbols, capacity, &count, resolution_hz, frame, 1);

    if (err != ESP_OK) {
        return err;
    }

    *out_count = count;
    return ESP_OK;
}

static esp_err_t transmit_symbols(daikin_ir_handle_t handle,
                                  const rmt_symbol_word_t *symbols,
                                  size_t symbol_count)
{
    rmt_transmit_config_t tx_config = {
        .loop_count = 0,
    };

    esp_err_t err = rmt_transmit(handle->channel,
                                 handle->encoder,
                                 symbols,
                                 symbol_count * sizeof(symbols[0]),
                                 &tx_config);
    if (err != ESP_OK) {
        ESP_LOGE("daikin_ir", "rmt_transmit failed: %s", esp_err_to_name(err));
        return err;
    }

    err = rmt_tx_wait_all_done(handle->channel, DAIKIN_IR_TX_TIMEOUT_MS);
    if (err != ESP_OK) {
        ESP_LOGE("daikin_ir", "rmt_tx_wait_all_done failed: %s", esp_err_to_name(err));
        esp_err_t e1 = rmt_disable(handle->channel);
        if (e1 != ESP_OK) {
            ESP_LOGE("daikin_ir", "rmt_disable failed: %s", esp_err_to_name(e1));
        }
        esp_err_t e2 = rmt_encoder_reset(handle->encoder);
        if (e2 != ESP_OK) {
            ESP_LOGE("daikin_ir", "rmt_encoder_reset failed: %s", esp_err_to_name(e2));
        }
        esp_err_t e3 = rmt_enable(handle->channel);
        if (e3 != ESP_OK) {
            ESP_LOGE("daikin_ir", "rmt_enable failed: %s", esp_err_to_name(e3));
        }
    }

    return err;
}

esp_err_t daikin_ir_new(const daikin_ir_config_t *config, daikin_ir_handle_t *ret_handle)
{
    if (config == NULL || ret_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *ret_handle = NULL;

    daikin_ir_context_t *ctx = calloc(1, sizeof(*ctx));
    if (ctx == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const uint32_t resolution_hz = config->resolution_hz != 0
                                       ? config->resolution_hz
                                       : DAIKIN_IR_DEFAULT_RESOLUTION_HZ;
    const uint32_t carrier_hz = config->carrier_hz != 0
                                    ? config->carrier_hz
                                    : DAIKIN_IR_DEFAULT_CARRIER_HZ;
    const float carrier_duty = config->carrier_duty_cycle > 0.0f
                                   ? config->carrier_duty_cycle
                                   : DAIKIN_IR_DEFAULT_CARRIER_DUTY;

    rmt_tx_channel_config_t tx_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = config->gpio_num,
        .mem_block_symbols = config->mem_block_symbols != 0
                                 ? config->mem_block_symbols
                                 : SOC_RMT_MEM_WORDS_PER_CHANNEL,
        .resolution_hz = resolution_hz,
        .trans_queue_depth = config->trans_queue_depth != 0 ? config->trans_queue_depth : 4,
        .flags.invert_out = config->invert_output,
    };

    esp_err_t err = rmt_new_tx_channel(&tx_config, &ctx->channel);
    if (err != ESP_OK) {
        free(ctx);
        return err;
    }

    rmt_carrier_config_t carrier_config = {
        .frequency_hz = carrier_hz,
        .duty_cycle = carrier_duty,
    };

    err = rmt_apply_carrier(ctx->channel, &carrier_config);
    if (err != ESP_OK) {
        rmt_del_channel(ctx->channel);
        free(ctx);
        return err;
    }

    rmt_copy_encoder_config_t encoder_config = {};
    err = rmt_new_copy_encoder(&encoder_config, &ctx->encoder);
    if (err != ESP_OK) {
        rmt_del_channel(ctx->channel);
        free(ctx);
        return err;
    }

    err = rmt_enable(ctx->channel);
    if (err != ESP_OK) {
        rmt_del_encoder(ctx->encoder);
        rmt_del_channel(ctx->channel);
        free(ctx);
        return err;
    }

    ctx->resolution_hz = resolution_hz;
    *ret_handle = ctx;

    return ESP_OK;
}

esp_err_t daikin_ir_del(daikin_ir_handle_t handle)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = rmt_disable(handle->channel);
    esp_err_t encoder_err = rmt_del_encoder(handle->encoder);
    esp_err_t channel_err = rmt_del_channel(handle->channel);

    free(handle);

    if (err != ESP_OK) {
        return err;
    }

    if (encoder_err != ESP_OK) {
        return encoder_err;
    }

    return channel_err;
}

esp_err_t daikin_ir_send(daikin_ir_handle_t handle, const daikin_ir_state_t *state)
{
    if (handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    daikin_ir_frames_t frames;
    esp_err_t err = daikin_ir_build_frames(state, &frames);
    if (err != ESP_OK) {
        return err;
    }

    rmt_symbol_word_t *symbols = calloc(DAIKIN_IR_SYMBOL_CAPACITY, sizeof(symbols[0]));
    if (symbols == NULL) {
        return ESP_ERR_NO_MEM;
    }

    size_t symbol_count = 0;

    err = build_preamble_symbols(handle->resolution_hz,
                                 symbols,
                                 DAIKIN_IR_SYMBOL_CAPACITY,
                                 &symbol_count);
    if (err != ESP_OK) {
        free(symbols);
        return err;
    }

    err = transmit_symbols(handle, symbols, symbol_count);
    if (err != ESP_OK) {
        free(symbols);
        return err;
    }

    for (size_t i = 0; i < DAIKIN_IR_FRAME_COUNT; ++i) {
        err = build_frame_symbols(&frames.frames[i],
                                  handle->resolution_hz,
                                  symbols,
                                  DAIKIN_IR_SYMBOL_CAPACITY,
                                  &symbol_count);
        if (err != ESP_OK) {
            free(symbols);
            return err;
        }

        err = transmit_symbols(handle, symbols, symbol_count);
        if (err != ESP_OK) {
            free(symbols);
            return err;
        }

        if (i + 1 < DAIKIN_IR_FRAME_COUNT) {
            vTaskDelay(pdMS_TO_TICKS(DAIKIN_IR_FRAME_GAP_MS));
        }
    }

    free(symbols);
    return ESP_OK;
}

const char *daikin_ir_mode_to_string(daikin_ir_mode_t mode)
{
    switch (mode) {
    case DAIKIN_IR_MODE_AUTO:
        return "auto";
    case DAIKIN_IR_MODE_DRY:
        return "dry";
    case DAIKIN_IR_MODE_COOL:
        return "cool";
    case DAIKIN_IR_MODE_HEAT:
        return "heat";
    case DAIKIN_IR_MODE_FAN:
        return "fan";
    default:
        return "unknown";
    }
}

const char *daikin_ir_fan_to_string(daikin_ir_fan_t fan)
{
    switch (fan) {
    case DAIKIN_IR_FAN_1:
        return "1";
    case DAIKIN_IR_FAN_2:
        return "2";
    case DAIKIN_IR_FAN_3:
        return "3";
    case DAIKIN_IR_FAN_4:
        return "4";
    case DAIKIN_IR_FAN_5:
        return "5";
    case DAIKIN_IR_FAN_AUTO:
        return "auto";
    case DAIKIN_IR_FAN_SILENT:
        return "silent";
    default:
        return "unknown";
    }
}
