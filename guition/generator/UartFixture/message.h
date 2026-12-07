#pragma once
namespace uart_fixture {
constexpr unsigned baud = 115200;
constexpr char message[] = "GUITION UART OK\r\n";
constexpr unsigned frame_level(unsigned byte, unsigned slot) {
    return slot==0 ? 0u : (slot==9 ? 1u : (byte>>(slot-1))&1u);
}
}
