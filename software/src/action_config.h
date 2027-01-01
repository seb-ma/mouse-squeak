#pragma once
// Settings of an action read from /actions/<action>/action.cfg: one "key = value" line per setting, # for a
// comment. As in squeak.cfg, an unreadable or out of range value is ignored.
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct ActionTuning {
  uint16_t cooldownMs = 0;
  uint16_t threshold = 0;
  uint16_t windowMs = 0;  // quick gestures only
  uint8_t volume = 0;
  uint8_t probability = 100;  // chance, in percent, that the action reacts
  uint32_t ledRgb = 0;
  uint16_t ledMs = 0;
};

// Modifies line (cuts the key and the value)
inline void parseActionLine(ActionTuning& c, char* line) {
  if (!strncmp(line, "\xEF\xBB\xBF", 3)) line += 3;  // UTF-8 byte order mark (BOM) at the start of the file
  while (isspace((unsigned char)*line)) line++;
  char* eq = strchr(line, '=');
  if (*line == '#' || !eq) return;
  char* end = eq;
  while (end > line && isspace((unsigned char)end[-1])) end--;
  *end = 0;
  const char* key = line;
  char* val = eq + 1;

  auto number = [](const char* s, long min, long max, long& out) {
    char* e;
    long v = strtol(s, &e, 10);
    if (e == s || v < min || v > max) return false;
    out = v;
    return true;
  };
  long v;
  if (!strcmp(key, "cooldown_ms")) { if (number(val, 0, 65535, v)) c.cooldownMs = v; }
  else if (!strcmp(key, "threshold")) { if (number(val, 1, 65535, v)) c.threshold = v; }
  else if (!strcmp(key, "window_ms")) { if (number(val, 1, 65535, v)) c.windowMs = v; }
  else if (!strcmp(key, "volume")) { if (number(val, 0, 100, v)) c.volume = v; }
  else if (!strcmp(key, "probability")) { if (number(val, 0, 100, v)) c.probability = v; }
  else if (!strcmp(key, "led")) {  // led=RRGGBB:ms (300 ms if the duration is missing)
    char* e;
    unsigned long rgb = strtoul(val, &e, 16);
    if (e == val || rgb > 0xFFFFFF) return;
    v = 300;
    if (*e == ':' && !number(e + 1, 0, 65535, v)) return;
    c.ledRgb = rgb;
    c.ledMs = v;
  }
}
