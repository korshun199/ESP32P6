#ifndef SCOPE_JP1_H
#define SCOPE_JP1_H

#include <stdint.h>
#include "esp_err.h"

enum {
    JP1_GND_PIN = 5, JP1_A0_PIN = 7, JP1_D0_PIN = 9, JP1_D1_PIN = 11,
    JP1_A0_GPIO = 52, JP1_D0_GPIO = 51, JP1_D1_GPIO = 50,
    JP1_A0_NOMINAL_RATE_HZ = 8000, JP1_A0_COUNT = 384,
};

/* Bench-only raw capture; no voltage/5 V claim. Not called by the SIM UI.
 * Single owner only. Discard out on any error. Requires approved hardware setup.
 */
esp_err_t scope_jp1_capture_a0_raw(uint16_t out[static JP1_A0_COUNT]);
typedef struct {
    uint32_t word;
    uint16_t index;
    int16_t parsed_channel;
    uint8_t parsed_unit;
    uint8_t available;
} scope_jp1_bad_a0_t;
/* Only meaningful after a call returned an invalid DMA result. */
scope_jp1_bad_a0_t scope_jp1_last_bad_a0(void);

/* Single conversion for diagnostics, only after DMA has released ADC2. */
esp_err_t scope_jp1_read_a0_once(int *raw);

/* Bench-only, simultaneous D0/D1. Timebase is nominal until measured.
 * Result: each byte carries D0 in bit 0 and D1 in bit 1. Discard on error.
 */
enum { JP1_LOGIC_NOMINAL_RATE_HZ = 1000000, JP1_LOGIC_COUNT = 4096, JP1_LOGIC_SCREEN_COUNT = 40960, JP1_LOGIC_WIDE_COUNT = 55296, JP1_LOGIC_COMPACT_COUNT = 10240, JP1_LOGIC_COMPACT_RATE_HZ = 250000 };
esp_err_t scope_jp1_capture_logic(uint8_t out[static JP1_LOGIC_COUNT]);
/* Packed two bits per sample; display-only. Short USB capture is unchanged. */
esp_err_t scope_jp1_capture_screen(uint8_t out[static JP1_LOGIC_SCREEN_COUNT/4]);
esp_err_t scope_jp1_capture_wide(uint8_t out[static JP1_LOGIC_WIDE_COUNT/4]);
esp_err_t scope_jp1_capture_compact(uint8_t out[static JP1_LOGIC_COMPACT_COUNT/4]);
esp_err_t scope_jp1_capture_xtal(uint8_t out[static JP1_LOGIC_SCREEN_COUNT/4]);
#endif
