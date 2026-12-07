#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <esp8266_peri.h>
#include "fixture.h"

// On the isolated test lead pair only. Push-pull 3.3V; not a shared I2C bus.
constexpr uint8_t scl=5, sda=13;
static_assert(D1==scl && D7==sda,"verified generator pin roles");
constexpr uint32_t clockPin=1UL<<scl,dataPin=1UL<<sda,both=clockPin|dataPin;
constexpr uint32_t ticksPerUs=F_CPU/1000000UL;
static_assert(F_CPU==80000000UL || F_CPU==160000000UL,"cycle clock");
static Fixture sequence=makeFixture();
static inline __attribute__((always_inline)) uint32_t cycles() {
    uint32_t now;
    asm volatile("rsr %0, ccount" : "=a"(now));
    return now;
}
static void IRAM_ATTR __attribute__((noinline)) replay(const Slice *s,size_t count) {
    auto deadline=cycles();
    for(size_t i=0;i<count;i++){
        const unsigned level=s[i].level;
        const uint32_t high=(level&1?clockPin:0)|(level&2?dataPin:0);
        GPOC=both^high;
        GPOS=high;
        deadline+=ticksPerUs*s[i].us;
        while(int32_t(cycles()-deadline)<0) {}
    }
}
void setup() {
    WiFi.persistent(false);
    WiFi.mode(WIFI_OFF);
    digitalWrite(scl,HIGH);digitalWrite(sda,HIGH);
    pinMode(scl,OUTPUT);pinMode(sda,OUTPUT);
}
void loop() {
    noInterrupts();
    replay(sequence.slices,sequence.n); // bounded < 450 us per packet
    interrupts();
    delay(3);
}
