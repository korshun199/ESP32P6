#include "paced.h"

#include "scope_jp1.h"
#include "driver/gptimer.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/adc_channel.h"
#include "soc/soc_caps.h"
#include <stdbool.h>

_Static_assert(JP1_A0_GPIO == ADC2_CHANNEL_3_GPIO_NUM, "Wrong JP1 mapping");

static bool IRAM_ATTR alarm_cb(gptimer_handle_t timer,
                                const gptimer_alarm_event_data_t *event, void *owner)
{
    (void)timer;
    (void)event;
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveIndexedFromISR((TaskHandle_t)owner, 1, &woken);
    return woken == pdTRUE;
}

esp_err_t paced_a0_capture(uint32_t period_us, paced_a0_sample_t out[static PACED_A0_COUNT])
{
    if (period_us < 100 || period_us > 2000) return ESP_ERR_INVALID_ARG;
    adc_oneshot_unit_handle_t adc = NULL;
    const adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_2 };
    const adc_oneshot_chan_cfg_t channel_cfg = {
        .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &adc);
    if (err != ESP_OK) return err;

    gptimer_handle_t timer = NULL;
    bool enabled = false, started = false;
    const gptimer_config_t timer_cfg = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT, .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000,
    };
    const gptimer_event_callbacks_t callbacks = { .on_alarm = alarm_cb };
    const gptimer_alarm_config_t alarm_cfg = {
        .alarm_count = period_us, .reload_count = 0, .flags.auto_reload_on_alarm = true,
    };
    if ((err = adc_oneshot_config_channel(adc, ADC_CHANNEL_3, &channel_cfg)) != ESP_OK) goto cleanup;
    // Use one untimed conversion to let the channel settle; never export it.
    int raw = 0;
    if ((err = adc_oneshot_read(adc, ADC_CHANNEL_3, &raw)) != ESP_OK) goto cleanup;
    if ((err = gptimer_new_timer(&timer_cfg, &timer)) != ESP_OK) goto cleanup;
    if ((err = gptimer_register_event_callbacks(timer, &callbacks, xTaskGetCurrentTaskHandle())) != ESP_OK) goto cleanup;
    if ((err = gptimer_set_alarm_action(timer, &alarm_cfg)) != ESP_OK) goto cleanup;
    if ((err = gptimer_enable(timer)) != ESP_OK) goto cleanup;
    enabled = true;
    (void)ulTaskNotifyTakeIndexed(1, pdTRUE, 0);
    const int64_t t0 = esp_timer_get_time();
    if ((err = gptimer_start(timer)) != ESP_OK) goto cleanup;
    started = true;
    const int64_t deadline = t0 + period_us * PACED_A0_COUNT + 20000;
    for (unsigned i = 0; i < PACED_A0_COUNT; ++i) {
        const uint32_t signals = ulTaskNotifyTakeIndexed(1, pdTRUE, pdMS_TO_TICKS(40) + 1);
        const int64_t now = esp_timer_get_time();
        if (signals == 0 || now > deadline) { err = ESP_ERR_TIMEOUT; break; }
        if (signals != 1) { err = ESP_ERR_INVALID_STATE; break; }
        err = adc_oneshot_read(adc, ADC_CHANNEL_3, &raw);
        const int64_t done = esp_timer_get_time();
        if (err != ESP_OK) break;
        if (raw < 0 || raw >= (1 << SOC_ADC_DIGI_MAX_BITWIDTH)) {
            err = ESP_ERR_INVALID_RESPONSE;
            break;
        }
        // Even a coalesced/lost interrupt that did not queue twice cannot be
        // silently passed as a uniformly timed conversion.
        if (now < t0 || done < now || done > deadline ||
            (i && (now - t0 <= out[i - 1].t_us ||
                   now - t0 - out[i - 1].t_us >= 2 * period_us))) {
            err = ESP_ERR_INVALID_STATE;
            break;
        }
        out[i] = (paced_a0_sample_t){
            .t_us = (uint32_t)(now - t0), .elapsed_us = (uint32_t)(done - now),
            .code = (uint16_t)raw,
        };
    }

cleanup:
    if (started) {
        const esp_err_t rc = gptimer_stop(timer);
        if (err == ESP_OK) err = rc;
    }
    if (enabled) {
        const esp_err_t rc = gptimer_disable(timer);
        if (err == ESP_OK) err = rc;
    }
    if (timer) {
        const esp_err_t rc = gptimer_del_timer(timer);
        if (err == ESP_OK) err = rc;
    }
    (void)ulTaskNotifyTakeIndexed(1, pdTRUE, 0);
    const esp_err_t close_err = adc_oneshot_del_unit(adc);
    return err == ESP_OK ? close_err : err;
}
