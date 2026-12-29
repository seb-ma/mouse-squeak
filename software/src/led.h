#pragma once
#include <Arduino.h>

// WS2812B LED: on for a few seconds at boot, then off (the LED off draws about 1 mA).
namespace Led {
void begin();
void set(uint8_t r, uint8_t g, uint8_t b);   // stays on
void off();
void flash(uint32_t rgb, uint16_t ms);       // 0xRRGGBB for ms, then off
void flashIfIdle(uint32_t rgb, uint16_t ms); // same, except during a blink (pairing in progress)
void blink(uint32_t rgb, uint32_t totalMs);  // blinks (2 Hz) for totalMs, then off
}  // namespace Led
