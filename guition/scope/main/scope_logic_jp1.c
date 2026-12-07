#include "scope_jp1.h"
#include "scope_logic_unpack.h"
#include <stdatomic.h>
#include <string.h>
#include "driver/parlio_rx.h"
#include "soc/parl_io_reg.h"
#include "esp_attr.h"

enum { PACKED_BYTES = JP1_LOGIC_WIDE_COUNT / 4 };
_Static_assert((JP1_LOGIC_COUNT/4) % 64 == 0, "short PARLIO alignment");
_Static_assert((JP1_LOGIC_COMPACT_COUNT/4) % 64 == 0, "compact PARLIO alignment");
_Static_assert(JP1_LOGIC_COMPACT_COUNT*4 == JP1_LOGIC_SCREEN_COUNT, "equal time windows");
_Static_assert(PACKED_BYTES % 64 == 0, "PARLIO DMA buffer alignment");
_Static_assert(PACKED_BYTES * 8 <= PARL_IO_RX_BITLEN_V, "PARLIO EOF bit count fits register");
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "ISR flag must be lock-free");
static DMA_ATTR __attribute__((aligned(64))) uint8_t packed[PACKED_BYTES];
static _Atomic unsigned received;
/* Acquired only on an explicit bench call. On error releasing DMA, keep
 * ownership and refuse a retry instead of reusing a possibly active buffer.
 */
static atomic_flag busy = ATOMIC_FLAG_INIT;

static bool IRAM_ATTR logic_done(parlio_rx_unit_handle_t unit,
                                 const parlio_rx_event_data_t *evt, void *ctx)
{
    (void)unit; (void)ctx;
    atomic_store_explicit(&received, (unsigned)evt->recv_bytes, memory_order_release);
    return false;
}

static esp_err_t capture(uint8_t *out,size_t length,unsigned rate_hz,parlio_clock_source_t clock,bool unpack)
{
    if (atomic_flag_test_and_set(&busy)) return ESP_ERR_INVALID_STATE;
    parlio_rx_unit_handle_t rx = NULL;
    parlio_rx_delimiter_handle_t delim = NULL;
    bool enabled = false, started = false;
    parlio_rx_unit_config_t pins = {
        .trans_queue_depth = 1,
        .max_recv_size = length,
        .data_width = 2,
        .clk_src = clock,
        .exp_clk_freq_hz = rate_hz,
        .clk_in_gpio_num = GPIO_NUM_NC,
        .clk_out_gpio_num = GPIO_NUM_NC,
        .valid_gpio_num = GPIO_NUM_NC,
    };
    for (size_t i = 0; i < PARLIO_RX_UNIT_MAX_DATA_WIDTH; ++i) pins.data_gpio_nums[i] = GPIO_NUM_NC;
    pins.data_gpio_nums[0] = JP1_D0_GPIO;
    pins.data_gpio_nums[1] = JP1_D1_GPIO;
    const parlio_rx_soft_delimiter_config_t delim_cfg = {
        .sample_edge = PARLIO_SAMPLE_EDGE_POS,
        .bit_pack_order = PARLIO_BIT_PACK_ORDER_LSB,
        .eof_data_len = length,
    };
    const parlio_rx_event_callbacks_t callbacks = { .on_receive_done = logic_done };
    atomic_store_explicit(&received, 0, memory_order_relaxed);
    esp_err_t err = parlio_new_rx_unit(&pins, &rx);
    if (err == ESP_OK) err = parlio_new_rx_soft_delimiter(&delim_cfg, &delim);
    if (err == ESP_OK) err = parlio_rx_unit_register_event_callbacks(rx, &callbacks, NULL);
    if (err == ESP_OK) {
        err = parlio_rx_unit_enable(rx, true);
        enabled = err == ESP_OK;
    }
    if (err == ESP_OK) {
        err = parlio_rx_soft_delimiter_start_stop(rx, delim, true);
        started = err == ESP_OK;
    }
    if (err == ESP_OK) {
        const parlio_receive_config_t capture = { .delimiter = delim };
        err = parlio_rx_unit_receive(rx, packed, length, &capture);
    }
    if (err == ESP_OK) err = parlio_rx_unit_wait_all_done(rx, 250);
    if (err == ESP_OK && atomic_load_explicit(&received, memory_order_acquire) != length) {
        err = ESP_ERR_INVALID_SIZE;
    }
    if (started) {
        const esp_err_t rc = parlio_rx_soft_delimiter_start_stop(rx, delim, false);
        if (err == ESP_OK) err = rc;
    }
    if (enabled) {
        const esp_err_t rc = parlio_rx_unit_disable(rx);
        if (rc != ESP_OK) return err == ESP_OK ? rc : err;
    }
    if (delim) {
        const esp_err_t rc = parlio_del_rx_delimiter(delim);
        if (rc != ESP_OK) return err == ESP_OK ? rc : err;
    }
    if (rx) {
        const esp_err_t rc = parlio_del_rx_unit(rx);
        if (rc != ESP_OK) return err == ESP_OK ? rc : err;
    }
    if (err == ESP_OK) {
        if(unpack) scope_logic_unpack_lsb(packed,length,out);
        else memcpy(out,packed,length);
    }
    atomic_flag_clear(&busy);
    return err;
}

esp_err_t scope_jp1_capture_logic(uint8_t out[static JP1_LOGIC_COUNT])
{
    return capture(out,JP1_LOGIC_COUNT/4,JP1_LOGIC_NOMINAL_RATE_HZ,PARLIO_CLK_SRC_DEFAULT,true);
}
esp_err_t scope_jp1_capture_screen(uint8_t out[static JP1_LOGIC_SCREEN_COUNT/4])
{
    return capture(out,JP1_LOGIC_SCREEN_COUNT/4,JP1_LOGIC_NOMINAL_RATE_HZ,PARLIO_CLK_SRC_DEFAULT,false);
}

esp_err_t scope_jp1_capture_wide(uint8_t out[static JP1_LOGIC_WIDE_COUNT/4])
{
    return capture(out,JP1_LOGIC_WIDE_COUNT/4,JP1_LOGIC_NOMINAL_RATE_HZ,PARLIO_CLK_SRC_DEFAULT,false);
}

esp_err_t scope_jp1_capture_compact(uint8_t out[static JP1_LOGIC_COMPACT_COUNT/4])
{
    return capture(out,JP1_LOGIC_COMPACT_COUNT/4,JP1_LOGIC_COMPACT_RATE_HZ,PARLIO_CLK_SRC_XTAL,false);
}

esp_err_t scope_jp1_capture_xtal(uint8_t out[static JP1_LOGIC_SCREEN_COUNT/4])
{
    return capture(out,JP1_LOGIC_SCREEN_COUNT/4,JP1_LOGIC_NOMINAL_RATE_HZ,PARLIO_CLK_SRC_XTAL,false);
}
