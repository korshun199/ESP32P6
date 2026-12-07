#ifndef SCOPE_UART_DECODE_H
#define SCOPE_UART_DECODE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { SCOPE_UART_BAUD = 115200 };
typedef enum { UART_BYTE, UART_FRAME_ERROR, UART_PARTIAL } uart_kind;
typedef struct { uart_kind kind; size_t at; uint8_t value; } uart_event;
typedef bool (*uart_sink)(void *, uart_event);
/* Passive, non-inverted 8N1. Four samples per byte; earliest in bits 1:0.
 * For initial synchronization, wait for a high idle interval (8.5 bits).
 * Once synchronized, back-to-back frames need only their normal stop bit.
 * Return false for invalid input; a false sink return ends a valid scan. */
bool scope_uart_decode(const uint8_t *raw,size_t count,unsigned lane,unsigned sample_hz,
                       uart_sink emit,void *arg);
#endif
