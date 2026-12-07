#ifndef I2C_DECODE_H
#define I2C_DECODE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum {
    I2C_START, I2C_RESTART, I2C_ADDRESS, I2C_ADDRESS10_PREFIX,
    I2C_DATA, I2C_STOP, I2C_PARTIAL, I2C_AMBIGUOUS
} i2c_kind;
typedef struct { i2c_kind kind; size_t at; uint8_t value; bool ack, read; } i2c_event;
typedef void (*i2c_sink)(void *, i2c_event);
/* Passive decoder, no peripheral or USB access. Each byte is four samples,
 * earliest in the low two bits. scl/sda are distinct bit indices 0 and 1.
 * Partial or ambiguous windows must not be reported as complete transfers. */
bool i2c_decode(const uint8_t *raw,size_t count,unsigned scl,unsigned sda,
                i2c_sink emit,void *arg);
#endif
