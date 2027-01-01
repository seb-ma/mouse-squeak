#pragma once
// Settings which can be changed without rebuilding: /squeak.cfg file of the SD card (key=value, one per line).
// Default values come from config.h; a missing, unknown or out of range key changes nothing.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "config.h"

struct Settings {
  uint32_t cpuMhz = Cfg::CPU_MHZ;
  uint32_t sleepIdleMs = Cfg::SLEEP_IDLE_MS;
  uint16_t cpi = Cfg::CPI;
  bool invertX = Cfg::INVERT_X;
  bool invertY = Cfg::INVERT_Y;
  bool swapXY = Cfg::SWAP_XY;
  bool wheelInvert = Cfg::WHEEL_INVERT;
  int wheelStepsPerNotch = Cfg::WHEEL_STEPS_PER_NOTCH;
  uint8_t ledBrightness = Cfg::LED_BRIGHTNESS;
  uint32_t ledBootMs = Cfg::LED_BOOT_MS;
  bool mic = Cfg::MIC_ENABLED;
  uint16_t soundThreshold = Cfg::SOUND_THRESHOLD;
  uint8_t volume = Cfg::DEFAULT_VOLUME;
  uint8_t vibMinDuty = Cfg::VIB_MIN_DUTY;
  uint32_t vibPwmHz = Cfg::VIB_PWM_HZ;
  bool fallbackVib = Cfg::FALLBACK_VIB_WHEN_EMPTY;
  uint16_t selfNoiseQuietMs = Cfg::SELF_NOISE_QUIET_MS;
  uint32_t hidReportMs = Cfg::HID_REPORT_MS;
  uint32_t debounceMs = Cfg::BUTTON_DEBOUNCE_MS;
  uint32_t pairingHoldMs = Cfg::PAIRING_HOLD_MS;
  uint32_t pairingWindowMs = Cfg::PAIRING_WINDOW_MS;
  uint32_t eraseBondsHoldMs = Cfg::ERASE_BONDS_HOLD_MS;
  // Reaction probabilities in percent: "probability=" for all actions, "probability.<action>=" for one of them
  static constexpr int MAX_ACTION_PROBABILITIES = 16;
  uint8_t probability = 100;
  struct { char action[20]; uint8_t value; } actionProbability[MAX_ACTION_PROBABILITIES] = {};
  int nActionProbabilities = 0;

  // The general value is ignored if useGeneral is false (startup and connection stay certain unless named)
  uint8_t probabilityOf(const char* action, bool useGeneral) const {
    for (int i = nActionProbabilities - 1; i >= 0; i--)  // the last line wins
      if (!strcmp(actionProbability[i].action, action)) return actionProbability[i].value;
    return useGeneral ? probability : 100;
  }
};

inline Settings settings;

inline void parseSettingsLine(Settings& s, const char* line) {
  if (!strncmp(line, "\xEF\xBB\xBF", 3)) line += 3;  // UTF-8 byte order mark (BOM) at the start of the file
  char key[32];
  long v;
  if (sscanf(line, " %31[a-z_.] = %ld", key, &v) != 2) return;  // also ignores comments (#)
  auto is = [&](const char* k, long min, long max) { return !strcmp(key, k) && v >= min && v <= max; };
  if (!strcmp(key, "cpu_mhz") && (v == 80 || v == 160 || v == 240)) s.cpuMhz = v;
  else if (is("probability", 0, 100)) s.probability = v;
  else if (!strncmp(key, "probability.", 12)) {
    const char* action = key + 12;
    if (v < 0 || v > 100 || !*action || strlen(action) >= sizeof(s.actionProbability[0].action)) return;
    if (s.nActionProbabilities >= Settings::MAX_ACTION_PROBABILITIES) return;
    auto& p = s.actionProbability[s.nActionProbabilities++];
    strcpy(p.action, action);
    p.value = v;
  }
  else if (is("sleep_s", 0, 86400)) s.sleepIdleMs = (uint32_t)v * 1000;
  else if (is("cpi", 100, 12000)) s.cpi = v;
  else if (is("invert_x", 0, 1)) s.invertX = v;
  else if (is("invert_y", 0, 1)) s.invertY = v;
  else if (is("swap_xy", 0, 1)) s.swapXY = v;
  else if (is("wheel_invert", 0, 1)) s.wheelInvert = v;
  else if (is("wheel_steps_per_notch", 1, 8)) s.wheelStepsPerNotch = v;
  else if (is("led_brightness", 0, 255)) s.ledBrightness = v;
  else if (is("led_boot_ms", 0, 60000)) s.ledBootMs = v;
  else if (is("mic", 0, 1)) s.mic = v;
  else if (is("sound_threshold", 1, 4095)) s.soundThreshold = v;
  else if (is("volume", 0, 100)) s.volume = v;
  else if (is("vib_min_duty", 0, 255)) s.vibMinDuty = v;
  // below 153 Hz, the PWM divider (40 MHz clock, 8 bits) overflows
  else if (is("vib_pwm_hz", 200, 20000)) s.vibPwmHz = v;
  else if (is("fallback_vib", 0, 1)) s.fallbackVib = v;
  else if (is("self_noise_quiet_ms", 0, 10000)) s.selfNoiseQuietMs = v;
  else if (is("hid_report_ms", 1, 100)) s.hidReportMs = v;
  else if (is("debounce_ms", 1, 100)) s.debounceMs = v;
  else if (is("pairing_hold_ms", 500, 5000)) s.pairingHoldMs = v;
  else if (is("pairing_window_s", 10, 600)) s.pairingWindowMs = (uint32_t)v * 1000;
  // always longer than the pairing press (5 s at most), to avoid erasing by mistake
  else if (is("erase_bonds_hold_ms", 6000, 30000)) s.eraseBondsHoldMs = v;
}

namespace SettingsFile {
void load();  // after Storage::begin()
}
