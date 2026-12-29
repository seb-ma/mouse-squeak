#include "vibration.h"
#include "settings.h"
#include <string.h>
#include <stdlib.h>
#include "config.h"

namespace {
using Vibration::Step;

// --- Built-in patterns (12) ---
const Step P_TAP[]        = {{255, 40}};
const Step P_DOUBLE[]     = {{255, 40}, {0, 70}, {255, 40}};
const Step P_TRIPLE[]     = {{255, 40}, {0, 70}, {255, 40}, {0, 70}, {255, 40}};
const Step P_LONG[]       = {{255, 400}};
const Step P_SOFT[]       = {{110, 120}, {160, 120}, {210, 120}, {160, 120}, {110, 120}};
const Step P_RAMP_UP[]    = {{100, 100}, {130, 100}, {160, 100}, {190, 100}, {220, 100}, {255, 200}};
const Step P_RAMP_DOWN[]  = {{255, 200}, {220, 100}, {190, 100}, {160, 100}, {130, 100}, {100, 100}};
const Step P_HEARTBEAT[]  = {{255, 80}, {0, 90}, {255, 120}, {0, 550}, {255, 80}, {0, 90}, {255, 120}};
const Step P_BUZZ[]       = {{255, 20}, {0, 20}, {255, 20}, {0, 20}, {255, 20}, {0, 20}, {255, 20}, {0, 20},
                             {255, 20}, {0, 20}, {255, 20}, {0, 20}, {255, 20}, {0, 20}, {255, 20}};
const Step P_SOS[]        = {{255, 80}, {0, 80}, {255, 80}, {0, 80}, {255, 80}, {0, 200},
                             {255, 240}, {0, 80}, {255, 240}, {0, 80}, {255, 240}, {0, 200},
                             {255, 80}, {0, 80}, {255, 80}, {0, 80}, {255, 80}};
const Step P_WAVE[]       = {{90, 60}, {150, 60}, {220, 60}, {255, 60}, {220, 60}, {150, 60}, {90, 60}, {0, 60},
                             {90, 60}, {150, 60}, {220, 60}, {255, 60}, {220, 60}, {150, 60}, {90, 60}};
const Step P_ALARM[]      = {{255, 200}, {0, 100}, {255, 200}, {0, 100}, {255, 200}};

struct Builtin {
  const char* name;
  const Step* steps;
  uint8_t count;
};
#define B(n, arr) {n, arr, (uint8_t)(sizeof(arr) / sizeof(arr[0]))}
const Builtin builtins[] = {
    B("tap", P_TAP),           B("double", P_DOUBLE),   B("triple", P_TRIPLE),
    B("long", P_LONG),         B("soft", P_SOFT),       B("ramp_up", P_RAMP_UP),
    B("ramp_down", P_RAMP_DOWN), B("heartbeat", P_HEARTBEAT), B("buzz", P_BUZZ),
    B("sos", P_SOS),           B("wave", P_WAVE),       B("alarm", P_ALARM),
};
#undef B
constexpr int BUILTIN_COUNT = sizeof(builtins) / sizeof(builtins[0]);

QueueHandle_t mailbox = nullptr;  // a single slot: the last pattern wins
volatile bool busy = false;

void setDuty(uint8_t duty) {
  if (duty > 0 && duty < settings.vibMinDuty) duty = settings.vibMinDuty;
  ledcWrite(Pin::PWM_VIB, duty);
}

void vibTask(void*) {
  Vibration::Pattern p;
  for (;;) {
    xQueuePeek(mailbox, &p, portMAX_DELAY);
    busy = true;  // before emptying the mailbox, so that playing() never goes through false
    xQueueReceive(mailbox, &p, 0);
    for (;;) {
      bool replaced = false;
      for (uint8_t r = 0; r < p.repeat && !replaced; r++) {
        for (uint8_t i = 0; i < p.count && !replaced; i++) {
          setDuty(p.steps[i].duty);
          // wait interrupted by a new pattern
          uint32_t end = millis() + p.steps[i].ms;
          while ((int32_t)(end - millis()) > 0) {
            if (uxQueueMessagesWaiting(mailbox) > 0) { replaced = true; break; }
            vTaskDelay(pdMS_TO_TICKS(2));
          }
        }
      }
      setDuty(0);
      if (replaced) {
        xQueueReceive(mailbox, &p, 0);
        continue;
      }
      break;
    }
    busy = false;
  }
}
}  // namespace

namespace Vibration {

void begin() {
  if (!ledcAttach(Pin::PWM_VIB, settings.vibPwmHz, 8)) LOG("Vibration motor: PWM at %lu Hz impossible\n", (unsigned long)settings.vibPwmHz);
  ledcWrite(Pin::PWM_VIB, 0);
  mailbox = xQueueCreate(1, sizeof(Pattern));
  xTaskCreate(vibTask, "vib", 3072, nullptr, 3, nullptr);
}

int builtinCount() { return BUILTIN_COUNT; }
const char* builtinName(int i) { return (i >= 0 && i < BUILTIN_COUNT) ? builtins[i].name : nullptr; }

int findBuiltin(const char* name) {
  for (int i = 0; i < BUILTIN_COUNT; i++)
    if (strcasecmp(name, builtins[i].name) == 0) return i;
  return -1;
}

bool playBuiltin(int index) {
  if (index < 0 || index >= BUILTIN_COUNT) return false;
  Pattern p;
  p.count = builtins[index].count;
  p.repeat = 1;
  memcpy(p.steps, builtins[index].steps, p.count * sizeof(Step));
  play(p);
  return true;
}

bool playing() { return busy || uxQueueMessagesWaiting(mailbox) > 0; }

void play(const Pattern& p) { xQueueOverwrite(mailbox, &p); }

void stop() {
  Pattern empty;
  empty.count = 0;
  empty.repeat = 1;
  xQueueOverwrite(mailbox, &empty);
}

uint32_t durationMs(const Pattern& p) {
  uint32_t one = 0;
  for (uint8_t i = 0; i < p.count; i++) one += p.steps[i].ms;
  return one * p.repeat;
}

bool parseText(const char* text, Pattern& out) {
  out.count = 0;
  out.repeat = 1;
  bool named = false;  // a built-in pattern name has already filled the steps
  const char* s = strncmp(text, "\xEF\xBB\xBF", 3) ? text : text + 3;  // possible UTF-8 byte order mark (BOM)
  while (*s) {
    const char* e = strchr(s, '\n');
    size_t len = e ? (size_t)(e - s) : strlen(s);
    char line[48];
    size_t n = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
    memcpy(line, s, n);
    line[n] = 0;
    s = e ? e + 1 : s + len;

    char* p = line;
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (*p == 0 || *p == '#') continue;
    if (*p < '0' || *p > '9') {  // "repeat=N" or name of a built-in pattern
      char* end = p + strlen(p);
      while (end > p && (end[-1] == ' ' || end[-1] == '\r' || end[-1] == '\t')) *--end = 0;
      if (strncasecmp(p, "repeat", 6) == 0) {
        char* q = p + 6;
        while (*q == ' ' || *q == '\t') q++;
        if (*q == '=') {
          long n = strtol(q + 1, nullptr, 10);
          out.repeat = (uint8_t)constrain(n, 1, (long)MAX_REPEAT);
        }
        continue;
      }
      if (named) continue;
      int idx = findBuiltin(p);
      if (idx < 0) continue;
      out.count = builtins[idx].count;
      memcpy(out.steps, builtins[idx].steps, out.count * sizeof(Step));
      named = true;
      continue;
    }
    if (named || out.count >= MAX_STEPS) continue;  // extra steps ignored
    char* rest = nullptr;
    long duty = strtol(p, &rest, 10);
    long ms = strtol(rest, nullptr, 10);
    if (ms <= 0) continue;
    out.steps[out.count].duty = (uint8_t)constrain(duty, 0, 255);
    out.steps[out.count].ms = (uint16_t)constrain(ms, 1, 5000);
    out.count++;
  }
  return out.count > 0;
}

}  // namespace Vibration
