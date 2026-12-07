#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <core_esp8266_waveform.h>

// Only the isolated 3.3V oscilloscope bench. No motor or servo attached.
constexpr uint8_t out0=5, out1=13;
static_assert(D1==out0 && D7==out1, "verified fixture pins");
constexpr uint32_t period_us=20000, d0_us=1000, d1_us=2000;
void setup()
{
    WiFi.persistent(false);
    WiFi.mode(WIFI_OFF);
    digitalWrite(out0,LOW);
    digitalWrite(out1,LOW);
    pinMode(out0,OUTPUT);
    pinMode(out1,OUTPUT);
    if(!startWaveform(out0,d0_us,period_us-d0_us) ||
       !startWaveform(out1,d1_us,period_us-d1_us)){
        stopWaveform(out0);
        stopWaveform(out1);
        pinMode(out0,INPUT);
        pinMode(out1,INPUT);
    }
}
void loop(){delay(100);}
