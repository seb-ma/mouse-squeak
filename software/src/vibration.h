#pragma once
#include <Arduino.h>

// Vibration motor driven by PWM (GPIO1 -> R11 -> Q1). A pattern is a sequence of steps
// {power 0..255, duration in ms}. A new pattern replaces the current one.
namespace Vibration {
struct Step {
  uint8_t duty;
  uint16_t ms;
};
constexpr size_t MAX_STEPS = 48;
struct Pattern {
  Step steps[MAX_STEPS];
  uint8_t count;
  uint8_t repeat = 1;  // number of runs of the pattern (1..MAX_REPEAT)
};
constexpr uint8_t MAX_REPEAT = 100;
uint32_t durationMs(const Pattern& p);  // total duration, repetitions included

void begin();
int builtinCount();
const char* builtinName(int index);
int findBuiltin(const char* name);  // -1 if unknown
bool playBuiltin(int index);
void play(const Pattern& p);
void stop();
bool playing();  // true while a pattern is running (the motor may still be turning)

// Reads a .vib file (text): either the name of a built-in pattern, or "power duration_ms" lines.
// Empty lines and lines starting with # are ignored. A "repeat=N" line (1..100) repeats the pattern
// N times, whether it is described by lines or by a built-in name. Returns false if nothing usable.
bool parseText(const char* text, Pattern& out);
}  // namespace Vibration
