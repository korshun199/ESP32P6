#ifndef SCOPE_SIM_H
#define SCOPE_SIM_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
enum { SCOPE_CAPTURE_RATE = 100000, SCOPE_CAPTURE_COUNT = 400 };
typedef struct { int16_t mv; uint8_t bits; } scope_sample_t;
scope_sample_t scope_sim_at(uint32_t us);
int scope_sim_export(FILE *out, uint32_t boot, uint32_t seq, bool logic);
#endif
