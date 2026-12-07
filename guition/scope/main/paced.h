#pragma once
#include <stdint.h>
#include "esp_err.h"
enum { PACED_A0_COUNT = 384 };
typedef struct {
    uint32_t t_us;         // Actual conversion start, relative to block start.
    uint32_t elapsed_us;   // Conversion call duration, not aperture.
    uint16_t code;
} paced_a0_sample_t;
/* Dedicated task only: exclusively owns task-notification slot 1. */
esp_err_t paced_a0_capture(uint32_t period_us, paced_a0_sample_t samples[static PACED_A0_COUNT]);
