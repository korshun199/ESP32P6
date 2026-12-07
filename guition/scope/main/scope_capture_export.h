#ifndef SCOPE_CAPTURE_EXPORT_H
#define SCOPE_CAPTURE_EXPORT_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
/* Exactly one sample source: raw A0 (ADC counts) or a pair of logic bits. */
int scope_capture_export(FILE *out, uint32_t boot, uint32_t seq, unsigned rate,
    const uint16_t *analog, const uint8_t *logic, size_t count);
#endif
