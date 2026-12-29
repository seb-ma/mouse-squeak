// Squeak firmware: a Bluetooth mouse that makes noises and vibrates.
// Board: XIAO ESP32-S3 + MCP23S17 + PMW3360 + MAX98357A + microSD + vibration motor + WS2812B.
#include <Arduino.h>
#include "audio.h"
#include "ble_mouse.h"
#include "bus.h"
#include "config.h"
#include "expander.h"
#include "input.h"
#include "led.h"
#include "mic.h"
#include "reactions.h"
#include "sdcard.h"
#include "settings.h"
#include "vibration.h"

void setup() {
#if SQUEAK_DEBUG
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // do not block when no PC is connected
#endif
  Bus::begin();
  Expander::begin();
  // 50 dB and fast release (1:500): suited to detecting loud noises rather than speech
  Expander::setMic(Expander::MicGain::Db50, Expander::MicAr::Ratio500);

  Storage::begin();          // optional: without a card, only the built-in vibrations work
  SettingsFile::load();      // /squeak.cfg, before anything which depends on it
  setCpuFrequencyMhz(settings.cpuMhz);
  LOG("CPU: %u MHz\n", (unsigned)getCpuFrequencyMhz());

  // LED on for a few seconds at power-up, then off (see Cfg::LED_BOOT_MS)
  Led::begin();
  Led::flash(0x2060FF, settings.ledBootMs);

  Vibration::begin();
  Audio::begin();
  Reactions::begin();
  BleMouse::begin("Squeak Mouse");
  Mic::begin();
  Input::begin();

  Reactions::trigger(Reactions::Action::Boot);
}

void loop() {
  // All the work is done by the FreeRTOS tasks (input, audio, vibration, reactions, led).
  vTaskDelay(pdMS_TO_TICKS(1000));
}
