#pragma once
#include <Arduino.h>

// "Listener": maps an action (click, movement, wheel...) to a sound and/or a vibration chosen
// in a directory of the SD card: /actions/<action_name>/
//   *.wav          possible sounds (one at random, weighted by "name@3.wav", see pick.h)
//   *.vib          possible vibrations (one at random): name of a built-in pattern or "power ms" lines, plus optional "repeat=N"
//   action.cfg     optional settings (cooldown_ms, threshold, window_ms, volume, probability, led=RRGGBB:ms), see action_config.h
// A sound AND a vibration are triggered together when the directory holds both.
namespace Reactions {
enum class Action : uint8_t {
  Boot, Connected, Disconnected, MouseMove, ClickLeft, ClickRight, ClickMiddle, ScrollUp, ScrollDown,
  SyncButton, Sound,
  MouseFast, ScrollFast, ClickFast,  // quick gestures, taking precedence over simple actions
  Count
};
const char* actionName(Action a);

void begin();                       // reads the directories of the SD card and starts the task
void rescan();                      // reads the SD card again (after files have changed)
void trigger(Action a);             // non blocking, usable from any task
void feedMotion(int dx, int dy);    // cumulates the movement; triggers MouseMove and MouseFast
void feedScroll();                  // one wheel notch; triggers ScrollFast if notches follow one another
void feedClick();                   // one click; triggers ClickFast if clicks come close together
void feedSound(int level);          // amplitude measured by the microphone; triggers Sound above the threshold
bool micQuiet();                    // true during and just after a sound or vibration (the microphone must ignore them)
void suspend(bool on);              // sleep: when suspend(true) returns, no more reaction can be started
}  // namespace Reactions
