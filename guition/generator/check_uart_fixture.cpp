#include "UartFixture/message.h"
extern "C" {
#include "uart_decode.h"
}
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

static bool take(void *arg,uart_event ev) {
    assert(ev.kind==UART_BYTE);
    static_cast<std::string *>(arg)->push_back(static_cast<char>(ev.value));
    return true;
}
int main() {
    constexpr unsigned clock=80000000;
    constexpr unsigned bit_ticks=(clock+uart_fixture::baud/2)/uart_fixture::baud;
    constexpr unsigned capture_ticks=80;
    unsigned cases=0;
    for(unsigned phase=0;phase<capture_ticks;++phase) for(unsigned lane=0;lane<2;++lane) {
        std::vector<uint8_t> raw;
        constexpr unsigned idle=32, bits=10*(sizeof uart_fixture::message-1);
        unsigned count=0;
        for(unsigned t=phase;t<(idle+bits+idle)*bit_ticks;t+=capture_ticks,++count) {
            unsigned bt=t/bit_ticks;
            unsigned level=1;
            if(bt>=idle && bt<idle+bits) {
                unsigned b=bt-idle;
                level=uart_fixture::frame_level(static_cast<uint8_t>(uart_fixture::message[b/10]),b%10);
            }
            if(count%4==0)raw.push_back(0);
            raw.back()|=(level<<lane)<<(2*(count%4));
        }
        std::string got;
        assert(scope_uart_decode(raw.data(),count,lane,1000000,take,&got));
        assert(got==uart_fixture::message);
        ++cases;
    }
    std::printf("PASS: UART Generator %s decoded in %u sample phases and lanes.\n","GUITION UART OK",cases);
}
