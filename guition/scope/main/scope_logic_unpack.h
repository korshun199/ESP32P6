#ifndef SCOPE_LOGIC_UNPACK_H
#define SCOPE_LOGIC_UNPACK_H
#include <stddef.h>
#include <stdint.h>
static inline void scope_logic_unpack_lsb(const uint8_t *packed, size_t bytes, uint8_t *out)
{
    while (bytes--) {
        const uint8_t byte = *packed++;
        for (unsigned shift = 0; shift < 8; shift += 2) *out++ = (byte >> shift) & 3U;
    }
}
#endif
