#pragma once
#include <stddef.h>
#include <stdint.h>
struct Slice { uint8_t level, us; };
struct Fixture {
    Slice slices[128]{};
    size_t n=0;
    unsigned span=0;
    uint8_t level=3;
    constexpr void put(bool scl,bool sda,uint8_t usec) {
        level=scl|(sda<<1);
        slices[n++]={level,usec};
        span+=usec;
    }
    constexpr bool data() const { return bool(level&2); }
    constexpr void emit_bit(bool high) {
        put(false,data(),1);
        put(false,high,4);
        put(true,high,5);
    }
    constexpr void byte(uint8_t v,bool ack) {
        for(int i=7;i>=0;i--) emit_bit(bool(v&(1u<<i)));
        emit_bit(!ack);
    }
    constexpr void start() {put(true,true,6);put(true,false,6);}
    constexpr void restart() {put(false,data(),1);put(false,true,4);start();}
    constexpr void stop() {put(false,data(),1);put(false,false,4);put(true,false,6);put(true,true,10);}
};
constexpr Fixture makeFixture() {
    Fixture f;
    f.start(); f.byte(0xd0,true); f.byte(0x00,true);
    f.restart(); f.byte(0xd1,true); f.byte(0x37,false); f.stop();
    return f;
}
static_assert(makeFixture().n==118 && makeFixture().span<450,"fixture duration");
