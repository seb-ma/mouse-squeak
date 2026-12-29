#pragma once
#include <Arduino.h>

// Audio playback to the MAX98357A (I2S). 16-bit PCM WAV, mono or stereo (mixed to mono), at 8, 16, 32,
// 44.1 or 48 kHz: the MAX98357A accepts neither 11.025, 12, 22.05 nor 24 kHz (16 kHz advised, the SPI bus
// is shared). A file at another rate is ignored.
// A new request replaces the current sound. The amplifier (ACT_AMP) is only powered while playing.
namespace Audio {
void begin();
void playFile(const char* path, uint8_t volume = 100);  // volume 0..100
void beep(uint16_t hz, uint16_t ms, uint8_t volume = 100);
void stop();
bool playing();  // true from the request until the end of the sound
}  // namespace Audio
