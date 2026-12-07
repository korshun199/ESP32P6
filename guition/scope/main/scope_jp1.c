#include "scope_jp1.h"
#include "esp_adc/adc_continuous.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include <stdatomic.h>
#include "soc/adc_channel.h"
#include "soc/soc_caps.h"
#include "hal/adc_ll.h"

_Static_assert(JP1_A0_GPIO == ADC2_CHANNEL_3_GPIO_NUM, "Wrong JP1 ADC mapping");
_Static_assert(JP1_A0_NOMINAL_RATE_HZ >= ADC_LL_SAMPLE_FREQ_THRES_LOW &&
               JP1_A0_NOMINAL_RATE_HZ <= ADC_LL_SAMPLE_FREQ_THRES_HIGH,
               "JP1 rate outside ESP32-P4 ADC driver range");
_Static_assert(JP1_D0_PIN - JP1_A0_PIN == 2 && JP1_D1_PIN - JP1_D0_PIN == 2 &&
               JP1_A0_PIN - JP1_GND_PIN == 2, "JP1 probes not in one column");

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "Overrun flag must be lock-free in ISR");

static _Atomic unsigned a0_overrun;
static scope_jp1_bad_a0_t last_bad;

scope_jp1_bad_a0_t scope_jp1_last_bad_a0(void)
{
    return last_bad;
}
static bool IRAM_ATTR on_a0_overrun(adc_continuous_handle_t handle,
                                    const adc_continuous_evt_data_t *evt,
                                    void *ctx)
{
    (void)handle; (void)evt; (void)ctx;
    atomic_store_explicit(&a0_overrun, 1, memory_order_relaxed);
    return false;
}

esp_err_t scope_jp1_capture_a0_raw(uint16_t out[static JP1_A0_COUNT])
{
    enum { FRAME = 64, FRAME_BYTES = FRAME * SOC_ADC_DIGI_RESULT_BYTES };
    _Static_assert(SOC_ADC_DIGI_RESULT_BYTES == sizeof(uint32_t), "P4 DMA word");
    last_bad = (scope_jp1_bad_a0_t){0};
    adc_continuous_handle_t handle = NULL;
    const adc_continuous_handle_cfg_t pool = {
        .max_store_buf_size = 8 * FRAME_BYTES,
        .conv_frame_size = FRAME_BYTES,
    };
    esp_err_t err = adc_continuous_new_handle(&pool, &handle);
    if (err != ESP_OK) return err;

    adc_digi_pattern_config_t pattern = {
        .atten = ADC_ATTEN_DB_12,
        .channel = ADC_CHANNEL_3,
        .unit = ADC_UNIT_2,
        .bit_width = SOC_ADC_DIGI_MAX_BITWIDTH,
    };
    const adc_continuous_config_t cfg = {
        .pattern_num = 1,
        .adc_pattern = &pattern,
        .sample_freq_hz = JP1_A0_NOMINAL_RATE_HZ,
        .conv_mode = ADC_CONV_SINGLE_UNIT_2,
    };
    const adc_continuous_evt_cbs_t callbacks = { .on_pool_ovf = on_a0_overrun };
    atomic_store_explicit(&a0_overrun, 0, memory_order_relaxed);
    err = adc_continuous_config(handle, &cfg);
    if (err == ESP_OK) err = adc_continuous_register_event_callbacks(handle, &callbacks, NULL);
    if (err == ESP_OK) err = adc_continuous_start(handle);
    if (err == ESP_OK) {
        const int64_t deadline = esp_timer_get_time() + 200000;
        uint32_t offset = 0;
        while (offset < JP1_A0_COUNT) {
            const int64_t left = deadline - esp_timer_get_time();
            if (left < 1000) { err = ESP_ERR_TIMEOUT; break; }
            adc_continuous_data_t data[FRAME];
            uint32_t count = 0;
            const uint32_t want = JP1_A0_COUNT - offset < FRAME ? JP1_A0_COUNT - offset : FRAME;
            uint32_t raw[FRAME], bytes = 0;
            err = adc_continuous_read(handle, (uint8_t *)raw, want * sizeof(*raw),
                                      &bytes, (uint32_t)(left / 1000));
            if (err != ESP_OK) break;
            if (bytes > want * sizeof(*raw)) { err = ESP_ERR_INVALID_SIZE; break; }
            err = adc_continuous_parse_data(handle, (const uint8_t *)raw,
                                            bytes, data, &count);
            if (err != ESP_OK) break;
            if (count == 0 || count > want) { err = ESP_ERR_INVALID_SIZE; break; }
            for (uint32_t i = 0; i < count; ++i) {
                if (!data[i].valid || data[i].unit != ADC_UNIT_2 ||
                    data[i].channel != ADC_CHANNEL_3 ||
                    data[i].raw_data >= (1U << SOC_ADC_DIGI_MAX_BITWIDTH)) {
                    last_bad = (scope_jp1_bad_a0_t){
                        .word = raw[i], .index = offset,
                        .parsed_channel = (int16_t)data[i].channel,
                        .parsed_unit = (uint8_t)data[i].unit, .available = 1,
                    };
                    err = ESP_ERR_INVALID_RESPONSE;
                    break;
                }
                out[offset++] = (uint16_t)data[i].raw_data;
            }
            if (err != ESP_OK) break;
        }
        const esp_err_t stop_err = adc_continuous_stop(handle);
        if (err == ESP_OK) err = stop_err;
        if (err == ESP_OK && atomic_load_explicit(&a0_overrun, memory_order_relaxed)) {
            err = ESP_ERR_INVALID_STATE;
        }
    }
    const esp_err_t free_err = adc_continuous_deinit(handle);
    return err == ESP_OK ? free_err : err;
}

esp_err_t scope_jp1_read_a0_once(int *out)
{
    adc_oneshot_unit_handle_t unit = NULL;
    const adc_oneshot_unit_init_cfg_t init = { .unit_id = ADC_UNIT_2 };
    const adc_oneshot_chan_cfg_t channel = {
        .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    esp_err_t err = adc_oneshot_new_unit(&init, &unit);
    if (err != ESP_OK) return err;
    int raw = -1;
    err = adc_oneshot_config_channel(unit, ADC_CHANNEL_3, &channel);
    if (err == ESP_OK) err = adc_oneshot_read(unit, ADC_CHANNEL_3, &raw);
    const esp_err_t free_err = adc_oneshot_del_unit(unit);
    if (err == ESP_OK) err = free_err;
    if (err == ESP_OK && (raw < 0 || raw >= (1 << SOC_ADC_DIGI_MAX_BITWIDTH))) {
        err = ESP_ERR_INVALID_RESPONSE;
    }
    if (err == ESP_OK) *out = raw;
    return err;
}
