#include "led.h"
#include "settings.h"
#include "config.h"

namespace {
enum class Mode : uint8_t { Off, Steady, Flash, Blink };
volatile Mode mode = Mode::Off;
volatile uint32_t color = 0;
volatile uint32_t untilMs = 0;
volatile uint32_t startMs = 0;
volatile bool dirty = true;

void write(uint32_t rgb) {
  uint8_t r = ((rgb >> 16) & 0xFF) * settings.ledBrightness / 255;
  uint8_t g = ((rgb >> 8) & 0xFF) * settings.ledBrightness / 255;
  uint8_t b = (rgb & 0xFF) * settings.ledBrightness / 255;
  rgbLedWrite(Pin::LED_DATA, r, g, b);
}

void ledTask(void*) {
  uint32_t shown = 0xFFFFFFFF;
  for (;;) {
    uint32_t now = millis();
    uint32_t want = 0;
    switch (mode) {
      case Mode::Off: want = 0; break;
      case Mode::Steady: want = color; break;
      case Mode::Flash:
        if ((int32_t)(now - untilMs) >= 0) { mode = Mode::Off; want = 0; } else want = color;
        break;
      case Mode::Blink:
        if ((int32_t)(now - untilMs) >= 0) { mode = Mode::Off; want = 0; }
        else want = (((now - startMs) / 250) % 2 == 0) ? color : 0;
        break;
    }
    if (want != shown || dirty) {
      write(want);
      shown = want;
      dirty = false;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
}  // namespace

namespace Led {
void begin() {
  write(0);
  xTaskCreate(ledTask, "led", 3072, nullptr, 1, nullptr);
}
void set(uint8_t r, uint8_t g, uint8_t b) {
  color = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  mode = Mode::Steady;
  dirty = true;
}
void off() { mode = Mode::Off; dirty = true; }
void flash(uint32_t rgb, uint16_t ms) {
  color = rgb;
  untilMs = millis() + ms;
  mode = Mode::Flash;
  dirty = true;
}
void flashIfIdle(uint32_t rgb, uint16_t ms) {
  if (mode != Mode::Blink) flash(rgb, ms);
}
void blink(uint32_t rgb, uint32_t totalMs) {
  color = rgb;
  startMs = millis();
  untilMs = startMs + totalMs;
  mode = Mode::Blink;
  dirty = true;
}
}  // namespace Led
