#include "reactions.h"
#include "settings.h"
#include <string.h>
#include <stdlib.h>
#include "action_config.h"
#include "audio.h"
#include "burst.h"
#include "config.h"
#include "led.h"
#include "pick.h"
#include "sdcard.h"
#include "vibration.h"

namespace {
using Reactions::Action;

constexpr size_t MAX_FILES = 12;
constexpr size_t NAME_LEN = 40;
constexpr int ACTIONS = (int)Action::Count;

const char* const NAMES[ACTIONS] = {"boot", "connected", "disconnected", "mouse_move", "click_left",
                                    "click_right", "click_middle", "scroll_up", "scroll_down", "button_sync", "sound",
                                    "mouse_fast", "scroll_fast", "click_fast"};

// Built-in vibration used when the directory of the action holds no vibration
// (pattern name, or nullptr to stay silent)
const char* const FALLBACK_VIB[ACTIONS] = {"soft", "double", "long", nullptr, "tap",
                                           "tap", "triple", nullptr, nullptr, "double",
                                           nullptr, nullptr, nullptr};

struct ActionConfig : ActionTuning {
  char sounds[MAX_FILES][NAME_LEN];
  char vibs[MAX_FILES][NAME_LEN];
  uint8_t nSounds = 0, nVibs = 0;
};

ActionConfig cfg[ACTIONS];
uint32_t lastTrigger[ACTIONS];
QueueHandle_t events = nullptr;
volatile uint32_t moveAccum = 0;
volatile uint32_t quietUntil = 0;
BurstDetector moveBurst, scrollBurst, clickBurst;  // fed by the "input" task only
uint32_t priorityUntil = 0;
bool priorityPlaying = false;
volatile bool suspended = false;
SemaphoreHandle_t handling = nullptr;  // taken while an action is being processed

bool isGesture(int i) { return i >= (int)Action::MouseFast; }

void setDefaults(int i) {
  ActionConfig& c = cfg[i];
  c = ActionConfig();
  c.cooldownMs = Cfg::DEFAULT_COOLDOWN_MS;
  c.threshold = Cfg::MOVE_THRESHOLD_COUNTS;
  c.volume = settings.volume;
  bool certain = i == (int)Action::Boot || i == (int)Action::Connected || i == (int)Action::Disconnected;
  c.probability = settings.probabilityOf(NAMES[i], !certain);
  switch ((Action)i) {
    case Action::MouseMove: c.cooldownMs = Cfg::MOVE_COOLDOWN_MS; break;
    case Action::Sound: c.cooldownMs = Cfg::SOUND_COOLDOWN_MS; c.threshold = settings.soundThreshold; break;
    case Action::MouseFast:
      c.cooldownMs = Cfg::FAST_MOVE_COOLDOWN_MS; c.threshold = Cfg::FAST_MOVE_COUNTS;
      c.windowMs = Cfg::FAST_MOVE_WINDOW_MS; break;
    case Action::ScrollFast:
      c.cooldownMs = Cfg::FAST_COOLDOWN_MS; c.threshold = Cfg::FAST_SCROLL_NOTCHES;
      c.windowMs = Cfg::FAST_SCROLL_WINDOW_MS; break;
    case Action::ClickFast:
      c.cooldownMs = Cfg::FAST_COOLDOWN_MS; c.threshold = Cfg::FAST_CLICK_COUNT;
      c.windowMs = Cfg::FAST_CLICK_WINDOW_MS; break;
    default: break;
  }
}

void feedGesture(BurstDetector& d, Action a, uint32_t w) {
  const ActionConfig& c = cfg[(int)a];
  if (d.feed(millis(), w, c.threshold, c.windowMs)) Reactions::trigger(a);
}

bool endsWith(const char* s, const char* ext) {
  size_t a = strlen(s), b = strlen(ext);
  return a >= b && strcasecmp(s + a - b, ext) == 0;
}

// Under Storage::Guard
void scanAction(int i) {
  setDefaults(i);
  ActionConfig& c = cfg[i];
  char dirPath[48];
  snprintf(dirPath, sizeof(dirPath), "/actions/%s", NAMES[i]);
  FsFile dir = Storage::fs().open(dirPath, O_RDONLY);
  if (!dir || !dir.isDir()) return;
  FsFile f;
  while (f.openNext(&dir, O_RDONLY)) {
    char name[NAME_LEN + 8];
    f.getName(name, sizeof(name));
    bool isDir = f.isDir();
    if (!isDir && !strcasecmp(name, "action.cfg")) {
      char buf[512];
      int n = f.read(buf, sizeof(buf) - 1);
      buf[n > 0 ? n : 0] = 0;
      for (char* line = strtok(buf, "\r\n"); line; line = strtok(nullptr, "\r\n")) parseActionLine(c, line);
    } else if (!isDir && strlen(name) < NAME_LEN) {
      if (endsWith(name, ".wav") && c.nSounds < MAX_FILES) strcpy(c.sounds[c.nSounds++], name);
      else if (endsWith(name, ".vib") && c.nVibs < MAX_FILES) strcpy(c.vibs[c.nVibs++], name);
    }
    f.close();
  }
  dir.close();
  LOG("Action %s: %u sound(s), %u vibration(s)\n", NAMES[i], c.nSounds, c.nVibs);
}

uint32_t playVibFile(int i, const char* name) {
  char path[96];
  snprintf(path, sizeof(path), "/actions/%s/%s", NAMES[i], name);
  char text[1024];
  {
    Storage::Guard g;
    FsFile f = Storage::fs().open(path, O_RDONLY);
    if (!f) return 0;
    int n = f.read(text, sizeof(text) - 1);
    text[n > 0 ? n : 0] = 0;
    f.close();
  }
  Vibration::Pattern p;
  if (!Vibration::parseText(text, p)) return 0;
  Vibration::play(p);
  return Vibration::durationMs(p);
}

void handle(int i) {
  uint32_t now = millis();
  ActionConfig& c = cfg[i];
  // While a quick gesture is playing, simple actions must not cut it (next notch or click)
  if (priorityPlaying && !isGesture(i)) {
    if ((int32_t)(priorityUntil - now) > 0 || Audio::playing() || Vibration::playing()) return;
    priorityPlaying = false;
  }
  if (lastTrigger[i] && now - lastTrigger[i] < c.cooldownMs) return;
  lastTrigger[i] = now ? now : 1;
  // Draw after the cooldown: a failed draw counts as a trigger, and a gesture which fails lets the simple actions play
  if (c.probability < 100 && random(100) >= c.probability) return;

  bool soundPlayed = false;
  int sound = pickWeighted(c.sounds, c.nSounds, esp_random());
  if (sound >= 0 && Storage::ready()) {
    char path[96];
    snprintf(path, sizeof(path), "/actions/%s/%s", NAMES[i], c.sounds[sound]);
    Audio::playFile(path, c.volume);
    soundPlayed = true;
  }
  uint32_t vibMs = 0;
  int vib = pickWeighted(c.vibs, c.nVibs, esp_random());
  if (vib >= 0 && Storage::ready()) {
    vibMs = playVibFile(i, c.vibs[vib]);
  } else if (settings.fallbackVib && FALLBACK_VIB[i] && !c.nVibs) {
    Vibration::playBuiltin(Vibration::findBuiltin(FALLBACK_VIB[i]));
  }
  // Without SD card, startup remains audible
  if (!soundPlayed && i == (int)Action::Boot && !Storage::ready()) Audio::beep(Cfg::BOOT_BEEP_HZ, 120, c.volume);
  if (c.ledMs) Led::flashIfIdle(c.ledRgb, c.ledMs);
  // A gesture without file stays silent and lets the simple actions play
  if (isGesture(i) && (soundPlayed || vibMs)) {
    priorityPlaying = true;
    priorityUntil = now + 300;  // time for the audio and vibration tasks to start
  }
  if (soundPlayed || c.nVibs || (settings.fallbackVib && FALLBACK_VIB[i]))
    quietUntil = millis() + vibMs + settings.selfNoiseQuietMs;
}

void reactionTask(void*) {
  uint8_t a;
  for (;;) {
    xQueueReceive(events, &a, portMAX_DELAY);
    xSemaphoreTake(handling, portMAX_DELAY);
    if (a < ACTIONS && !suspended) handle(a);
    xSemaphoreGive(handling);
  }
}
}  // namespace

namespace Reactions {

const char* actionName(Action a) { return NAMES[(int)a]; }

void rescan() {
  if (!Storage::ready()) return;
  Storage::Guard g;
  for (int i = 0; i < ACTIONS; i++) scanAction(i);
}

void begin() {
  for (int i = 0; i < ACTIONS; i++) setDefaults(i);
  rescan();
  events = xQueueCreate(16, sizeof(uint8_t));
  handling = xSemaphoreCreateMutex();
  xTaskCreate(reactionTask, "reactions", 6144, nullptr, 2, nullptr);
}

void suspend(bool on) {
  suspended = on;
  if (!on) return;
  xSemaphoreTake(handling, portMAX_DELAY);  // waits for the end of the current action
  xSemaphoreGive(handling);
  xQueueReset(events);
}

void trigger(Action a) {
  if (suspended) return;
  uint8_t v = (uint8_t)a;
  xQueueSend(events, &v, 0);
}

void feedMotion(int dx, int dy) {
  moveAccum += abs(dx) + abs(dy);
  if (moveAccum >= cfg[(int)Action::MouseMove].threshold) {
    moveAccum = 0;
    trigger(Action::MouseMove);
  }
  feedGesture(moveBurst, Action::MouseFast, abs(dx) + abs(dy));
}

void feedScroll() { feedGesture(scrollBurst, Action::ScrollFast, 1); }

void feedClick() { feedGesture(clickBurst, Action::ClickFast, 1); }

void feedSound(int level) {
  if (level >= cfg[(int)Action::Sound].threshold) trigger(Action::Sound);
}

bool micQuiet() {
  // As long as the mouse makes noise, the delay starts again: it therefore runs from the end of the sound or vibration
  if (Audio::playing() || Vibration::playing()) {
    quietUntil = millis() + settings.selfNoiseQuietMs;
    return true;
  }
  return (int32_t)(quietUntil - millis()) > 0;
}

}  // namespace Reactions
