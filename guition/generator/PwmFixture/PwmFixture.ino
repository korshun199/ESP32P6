#include <Arduino.h>
#include <ESP8266WiFi.h>

// Isolated scope bench only, 3.3 V, no active bus or motor connection.
constexpr uint8_t out0 = 5, out1 = 13;
static_assert(D1 == out0 && D7 == out1, "verified generator wiring");
void setup() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  analogWriteFreq(1000);
  analogWriteRange(100);
  analogWrite(out0, 25);
  analogWrite(out1, 75);
}
void loop() { delay(100); }
