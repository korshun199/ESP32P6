#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <esp8266_peri.h>
#include "message.h"

// Isolated 3.3 V scope fixture only. Do not attach this output to a live bus.
constexpr uint8_t tx=5, spare=13; // Existing Generator D1 and D7 leads.
static_assert(D1==tx && D7==spare,"verified fixture leads");
static_assert(F_CPU==80000000UL || F_CPU==160000000UL,"cycle clock");
constexpr uint32_t mask=1UL<<tx;
constexpr uint32_t ticks=(F_CPU+uart_fixture::baud/2)/uart_fixture::baud;
static uint8_t levels[10*(sizeof uart_fixture::message-1)];
static inline __attribute__((always_inline)) uint32_t cycles()
{
    uint32_t now;
    asm volatile("rsr %0, ccount" : "=a"(now));
    return now;
}
static void IRAM_ATTR __attribute__((noinline)) send_fixture()
{
    uint32_t deadline=cycles();
    for(unsigned i=0;i<sizeof levels;i++){
        if(levels[i]) GPOS=mask;else GPOC=mask;
        deadline+=ticks;
        while(int32_t(cycles()-deadline)<0){}
    }
}
void setup()
{
    WiFi.persistent(false);WiFi.mode(WIFI_OFF);
    pinMode(spare,INPUT);
    digitalWrite(tx,HIGH);pinMode(tx,OUTPUT);
    for(unsigned i=0;i<sizeof uart_fixture::message-1;i++)
        for(unsigned b=0;b<10;b++)levels[10*i+b]=uart_fixture::frame_level(uint8_t(uart_fixture::message[i]),b);
}
void loop()
{
    noInterrupts();
    send_fixture(); // About 1.5 ms of bounded replay.
    interrupts();
    delay(8);
}
