#pragma once
// Hardware configuration and settings of the Squeak firmware.
// Pins come from the schematic (squeak.kicad_sch): nets and GPIO numbers of the XIAO ESP32-S3.
#include <Arduino.h>

#ifndef SQUEAK_DEBUG
#define SQUEAK_DEBUG 0
#endif
#if SQUEAK_DEBUG
#define LOG(...) Serial.printf(__VA_ARGS__)
#else
#define LOG(...) do {} while (0)
#endif

namespace Pin {
constexpr int PWM_VIB      = 1;   // base of Q1 (vibration motor) through R11
constexpr int SPK_DATA     = 2;   // MAX98357A DIN
constexpr int LED_DATA     = 3;   // WS2812B
constexpr int MIC_OUTPUT   = 4;   // MAX9814 analog output (continuous ADC, see mic.cpp)
constexpr int LRCLK        = 5;   // I2S word select
constexpr int BCLK         = 6;   // I2S bit clock
constexpr int NCS_EXPANDER = 43;  // CS of the MCP23S17 (also an input of the U7 NAND gates)
constexpr int EXPANDER_IT  = 44;  // INTA of the MCP23S17, active low
constexpr int SCLK         = 7;
constexpr int MISO         = 8;
constexpr int MOSI         = 9;
}  // namespace Pin

// MCP23S17: port A = inputs, port B = control outputs
namespace GpaBit {
constexpr uint8_t SYNC     = 1 << 0;  // BTN_SYNCHRO (SW1), active low
constexpr uint8_t MOTION   = 1 << 1;  // MOTION_IT of the PMW3360, active low
constexpr uint8_t LEFT     = 1 << 2;  // BTN_LEFT, active low
constexpr uint8_t MIDDLE   = 1 << 3;  // BTN_MIDDLE, active low
constexpr uint8_t RIGHT    = 1 << 4;  // BTN_RIGHT, active low
constexpr uint8_t SCROLL_B = 1 << 5;  // wheel phototransistor, active high
constexpr uint8_t SCROLL_A = 1 << 6;  // wheel phototransistor, active high
}  // namespace GpaBit
namespace GpbBit {
constexpr uint8_t MIC_SHDN  = 1 << 0;  // ~SHDN of the MAX9814: 1 = microphone on, 0 = off (new, see PCB)
constexpr uint8_t ACT_AMP   = 1 << 2;  // SD_MODE of the MAX98357A: 1 = amplifier on, left channel
constexpr uint8_t LD_VDD    = 1 << 3;  // powers the wheel IR LED (R10 100 ohms)
constexpr uint8_t MIC_AR    = 1 << 4;  // A/R of the MAX9814 (high impedance = 1:4000)
constexpr uint8_t MIC_GAIN  = 1 << 5;  // GAIN of the MAX9814 (high impedance = 60 dB)
constexpr uint8_t CS_SDCARD = 1 << 6;  // 1 + NCS_EXPANDER high => SD card selected
constexpr uint8_t CS_MOTION = 1 << 7;  // 1 + NCS_EXPANDER high => PMW3360 selected
}  // namespace GpbBit

namespace Cfg {
// --- Power consumption ---
// ESP32 frequency in MHz: 80, 160 or 240 (Bluetooth requires at least 80).
// Can be set without rebuilding: cpu_mhz= line of the /squeak.cfg file of the SD card.
constexpr uint32_t CPU_MHZ = 240;

// --- Mouse ---
constexpr uint16_t CPI              = 1600;   // 100 to 12000, in steps of 100
constexpr bool     INVERT_X         = false;
constexpr bool     INVERT_Y         = false;
constexpr bool     SWAP_XY          = false;
constexpr bool     WHEEL_INVERT     = false;
constexpr int      WHEEL_STEPS_PER_NOTCH = 2; // quadrature steps per wheel notch (to adjust)
constexpr uint32_t HID_REPORT_MS    = 8;      // 125 Hz max on the BLE link
constexpr uint32_t BUTTON_DEBOUNCE_MS = 10;   // button debounce
constexpr uint32_t PAIRING_HOLD_MS  = 1500;   // 1.5 s press on SYNCHRO: opens the pairing window
constexpr uint32_t PAIRING_WINDOW_MS = 60000; // time during which a new computer can pair
constexpr uint32_t ERASE_BONDS_HOLD_MS = 8000; // 8 s press: forgets all computers

// --- LED ---
constexpr uint32_t LED_BOOT_MS      = 5000;   // LED on at boot, then off
constexpr uint8_t  LED_BRIGHTNESS   = 40;     // 0..255

// --- Reactions (listener) ---
constexpr uint16_t MOVE_THRESHOLD_COUNTS = 1500; // cumulated movement before triggering "mouse_move"
constexpr uint16_t DEFAULT_COOLDOWN_MS   = 250;
constexpr uint16_t MOVE_COOLDOWN_MS      = 1500;
// Quick gestures: the threshold must be reached in less than the window (adjustable in action.cfg)
constexpr uint16_t FAST_MOVE_COUNTS    = 3000;  // sensor counts, about 0.5 m/s at 1600 CPI
constexpr uint16_t FAST_MOVE_WINDOW_MS = 100;
constexpr uint16_t FAST_MOVE_COOLDOWN_MS = 2000;
constexpr uint16_t FAST_SCROLL_NOTCHES   = 6;   // wheel notches
constexpr uint16_t FAST_SCROLL_WINDOW_MS = 500;
constexpr uint16_t FAST_CLICK_COUNT     = 3;   // clicks, any button
constexpr uint16_t FAST_CLICK_WINDOW_MS = 800;
constexpr uint16_t FAST_COOLDOWN_MS      = 1500; // fast scrolling and quick clicks
constexpr bool     FALLBACK_VIB_WHEN_EMPTY = true; // built-in vibration if the directory of the action is empty

// --- Microphone (sound level trigger) ---
constexpr bool     MIC_ENABLED      = true;
constexpr uint16_t SOUND_THRESHOLD  = 1500;   // peak-to-peak amplitude over 10 ms, in ADC counts (0..4095)
constexpr uint16_t SOUND_COOLDOWN_MS = 2000;
constexpr uint16_t SELF_NOISE_QUIET_MS = 700; // microphone ignored after a sound or vibration (the mouse hears itself)

// --- Sleep ---
// After this delay without click, movement nor wheel: Bluetooth off, ESP32 in light sleep, wake-up on
// INTA (click or movement). 0 = never. Beware: USB serial is cut during sleep.
constexpr uint32_t SLEEP_IDLE_MS    = 60000;

// --- Audio ---
constexpr uint8_t  DEFAULT_VOLUME   = 70;     // 0..100
constexpr uint16_t BOOT_BEEP_HZ     = 880;    // beep if there is no SD card / no sound for "boot"

// --- Vibration ---
constexpr uint32_t VIB_PWM_HZ       = 2000;
constexpr uint8_t  VIB_MIN_DUTY     = 90;     // below this, the motor does not start: 0 stays 0, 1..255 is mapped to MIN..255
}  // namespace Cfg
