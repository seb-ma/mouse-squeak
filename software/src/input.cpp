#include "input.h"
#include "settings.h"
#include <Arduino.h>
#include "ble_mouse.h"
#include "bus.h"
#include "config.h"
#include "expander.h"
#include "audio.h"
#include "led.h"
#include "mic.h"
#include "vibration.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "pmw3360.h"
#include "reactions.h"

namespace {
using Reactions::Action;

SemaphoreHandle_t irq = nullptr;
bool sensorOk = false;

void IRAM_ATTR onExpanderIrq() {
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(irq, &woken);
  if (woken) portYIELD_FROM_ISR();
}

// State accumulated between two BLE reports
int32_t accDx = 0, accDy = 0;
int32_t accWheel = 0;
uint8_t hidButtons = 0;
bool buttonsChanged = false;

// Quadrature decoding of the wheel: index = (old << 2) | new, value = -1, 0 or +1
const int8_t QUAD[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
int quadAcc = 0;
uint8_t prevPins = 0xFF;

uint8_t wheelState(uint8_t pins) {
  return (((pins & GpaBit::SCROLL_A) ? 1 : 0) << 1) | ((pins & GpaBit::SCROLL_B) ? 1 : 0);
}

uint32_t lastActivity = 0;
void noteActivity() { lastActivity = millis(); }

uint32_t syncPressedAt = 0;
uint8_t syncStage = 0;   // 0 = short press, 1 = pairing window open, 2 = pairings erased

void setButton(uint8_t mask, bool pressed) {
  uint8_t before = hidButtons;
  if (pressed) hidButtons |= mask; else hidButtons &= ~mask;
  if (before != hidButtons) buttonsChanged = true;
}

// Button debounce: a change is taken at once (no latency), then the pin is ignored for
// BUTTON_DEBOUNCE_MS. The wheel and MOTION_IT go through without filtering.
uint8_t debounce(uint8_t raw) {
  static const uint8_t bits[] = {GpaBit::SYNC, GpaBit::LEFT, GpaBit::MIDDLE, GpaBit::RIGHT};
  static uint32_t changedAt[4];
  uint32_t now = millis();
  uint8_t out = raw;
  for (int i = 0; i < 4; i++) {
    if (!((raw ^ prevPins) & bits[i])) continue;
    if (now - changedAt[i] < settings.debounceMs) out ^= bits[i];  // bounce: keep the old state
    else changedAt[i] = now;
  }
  return out;
}

void processPins(uint8_t raw) {
  uint8_t pins = debounce(raw);
  uint8_t changed = pins ^ prevPins;
  if (!changed) return;
  noteActivity();

  struct Btn { uint8_t pin; uint8_t hid; Action action; };
  static const Btn btns[] = {{GpaBit::LEFT, BleMouse::BTN_LEFT, Action::ClickLeft},
                             {GpaBit::RIGHT, BleMouse::BTN_RIGHT, Action::ClickRight},
                             {GpaBit::MIDDLE, BleMouse::BTN_MIDDLE, Action::ClickMiddle}};
  for (const Btn& b : btns) {
    if (!(changed & b.pin)) continue;
    bool pressed = !(pins & b.pin);  // active low
    setButton(b.hid, pressed);
    if (pressed) {
      Reactions::trigger(b.action);
      Reactions::feedClick();
    }
  }

  if (changed & GpaBit::SYNC) {
    if (!(pins & GpaBit::SYNC)) {
      syncPressedAt = millis();
      syncStage = 0;
    } else if (syncStage == 0 && syncPressedAt) {
      Reactions::trigger(Action::SyncButton);
    }
  }

  if (changed & (GpaBit::SCROLL_A | GpaBit::SCROLL_B)) {
    int step = QUAD[(wheelState(prevPins) << 2) | wheelState(pins)];
    if (settings.wheelInvert) step = -step;
    quadAcc += step;
    if (quadAcc >= settings.wheelStepsPerNotch) {
      quadAcc = 0;
      accWheel += 1;
      Reactions::trigger(Action::ScrollUp);
      Reactions::feedScroll();
    } else if (quadAcc <= -settings.wheelStepsPerNotch) {
      quadAcc = 0;
      accWheel -= 1;
      Reactions::trigger(Action::ScrollDown);
      Reactions::feedScroll();
    }
  }
  prevPins = pins;
}

void flush(bool force) {
  static uint32_t lastSend = 0, failedSince = 0;
  static bool failing = false;
  uint32_t now = millis();
  bool pending = accDx || accDy || accWheel || buttonsChanged;
  if (!pending) return;
  // A button change is sent at once, except after a failure: the retry then follows the normal pace
  if (!force && (!buttonsChanged || failing) && now - lastSend < settings.hidReportMs) return;
  int16_t dx = (int16_t)constrain(accDx, -32767, 32767);
  int16_t dy = (int16_t)constrain(accDy, -32767, 32767);
  int8_t wh = (int8_t)constrain(accWheel, -127, 127);
  lastSend = now;
  if (!BleMouse::send(hidButtons, dx, dy, wh)) {
    if (!failing) failedSince = now;
    failing = true;
    // Link blocked: forget the movement, so that the pointer does not jump when it resumes. The state of
    // the buttons remains to be sent (otherwise a button could stay pressed on the computer side).
    if (now - failedSince > 250) accDx = accDy = accWheel = 0;
    return;
  }
  failing = false;
  accDx -= dx;
  accDy -= dy;
  accWheel -= wh;
  buttonsChanged = false;
}

// Wheel IR LED. The changing light toggles the phototransistors: start again from their new state,
// without counting a notch.
bool wheelLedOn = false;
void setWheelLed(bool on) {
  constexpr uint8_t SCROLL = GpaBit::SCROLL_A | GpaBit::SCROLL_B;
  wheelLedOn = on;
  Expander::setWheelLed(on);
  delay(2);
  prevPins = (prevPins & ~SCROLL) | (Expander::readGpioA() & SCROLL);
  quadAcc = 0;
}

bool canSleep() {
  if (!settings.sleepIdleMs) return false;
  // millis() read again here: lastActivity may be more recent than the time at the start of the loop, and the
  // unsigned difference would become huge (sleep in the middle of a movement)
  if (millis() - lastActivity < settings.sleepIdleMs) return false;
  if (accDx || accDy || accWheel || buttonsChanged || hidButtons) return false;
  if (!(prevPins & GpaBit::SYNC)) return false;                // SYNCHRO button held
  if (BleMouse::pairingOpen()) return false;                   // pairing in progress
  return !Audio::playing() && !Vibration::playing();
}

// Light sleep: Bluetooth off, wake-up by INTA (GPIO44, active low) on click or movement (wheel LED off).
// GPIO44 is not an RTC pin: deep sleep could not be woken up by it.
void sleepUntilActivity() {
  Reactions::suspend(true);
  if (Audio::playing() || Vibration::playing()) {  // a reaction has just started: try again later
    Reactions::suspend(false);
    return;
  }
  LOG("Going to sleep\n");
  Mic::pause();
  Led::off();
  setWheelLed(false);             // the wheel will not be read while asleep
  Expander::setAmp(false);
  BleMouse::end();
  detachInterrupt(digitalPinToInterrupt(Pin::EXPANDER_IT));

  // This read clears INTA; otherwise the wake-up would be immediate. Stopping Bluetooth may have taken a while:
  // if the mouse moved or a button was pressed in the meantime, do not sleep. This is essential for movement:
  // MOTION_IT stays low as long as the sensor is not read, there would be no more change to wake up.
  constexpr uint8_t BUTTONS = GpaBit::SYNC | GpaBit::LEFT | GpaBit::MIDDLE | GpaBit::RIGHT;
  uint8_t r[5];
  Expander::readRegs(0x0E, r, sizeof(r));
  bool active = (r[0] & BUTTONS) || (~r[4] & BUTTONS) || (sensorOk && !(r[4] & GpaBit::MOTION));
  if (!active && digitalRead(Pin::EXPANDER_IT) != LOW) {
    gpio_wakeup_enable((gpio_num_t)Pin::EXPANDER_IT, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_light_sleep_start();
    gpio_wakeup_disable((gpio_num_t)Pin::EXPANDER_IT);
  }

  attachInterrupt(digitalPinToInterrupt(Pin::EXPANDER_IT), onExpanderIrq, FALLING);
  noteActivity();
  Reactions::suspend(false);
  if (r[0] & BUTTONS) processPins(r[2]);  // short click while falling asleep: sound and vibration anyway
  BleMouse::begin("Squeak Mouse");
  Mic::resume();
  LOG("Awake\n");
}

void inputTask(void*) {
  bool wasPairing = false;
  uint32_t lastMotionPoll = 0;
  prevPins = Expander::readGpioA();
  noteActivity();

  for (;;) {
    bool pending = accDx || accDy || accWheel || buttonsChanged;
    xSemaphoreTake(irq, pdMS_TO_TICKS(pending ? settings.hidReportMs : 20));
    uint32_t now = millis();

    // INTFA, INTFB, INTCAPA, INTCAPB, GPIOA: the state captured at the interrupt avoids missing a wheel step
    uint8_t r[5];
    Expander::readRegs(0x0E, r, sizeof(r));
    if (r[0]) processPins(r[2]);
    processPins(r[4]);

    // Movement: MOTION_IT pin low, or regular read while the mouse is moving
    if (sensorOk && (!(r[4] & GpaBit::MOTION) || now - lastMotionPoll < 20)) {
      int16_t x, y;
      if (Pmw3360::readMotion(x, y)) {
        lastMotionPoll = now;
        noteActivity();
        if (settings.swapXY) { int16_t t = x; x = y; y = t; }
        if (settings.invertX) x = -x;
        if (settings.invertY) y = -y;
        accDx += x;
        accDy += y;
        Reactions::feedMotion(x, y);
      }
    }

    // Long press on SYNCHRO: 1.5 s = pairing window (1 min), 8 s = forget all computers
    if (!(prevPins & GpaBit::SYNC) && syncPressedAt) {
      uint32_t held = millis() - syncPressedAt;  // not now: the press may date from after the start of the loop
      if (syncStage < 2 && held >= settings.eraseBondsHoldMs) {
        syncStage = 2;
        BleMouse::eraseBonds();
        Led::flash(0xFF0000, 1000);
      } else if (syncStage == 0 && held >= settings.pairingHoldMs) {
        syncStage = 1;
        BleMouse::openPairing(settings.pairingWindowMs);
        Led::blink(0x0000FF, settings.pairingWindowMs);
      }
    }
    BleMouse::tick();

    // The wheel IR LED is only on when the mouse is connected
    bool connected = BleMouse::connected();
    if (connected != wheelLedOn) {
      setWheelLed(connected);
      noteActivity();  // connection or disconnection: no sleep right after
    }
    bool pairing = BleMouse::pairingOpen();
    if (pairing != wasPairing) noteActivity();
    wasPairing = pairing;

    flush(false);

    if (canSleep()) sleepUntilActivity();
  }
}
}  // namespace

namespace Input {

void begin() {
  irq = xSemaphoreCreateBinary();
  sensorOk = Pmw3360::begin(settings.cpi);
  if (!sensorOk) LOG("PMW3360 sensor not detected: no movement\n");
  pinMode(Pin::EXPANDER_IT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(Pin::EXPANDER_IT), onExpanderIrq, FALLING);
  xTaskCreatePinnedToCore(inputTask, "input", 8192, nullptr, 6, nullptr, 1);
}

}  // namespace Input
