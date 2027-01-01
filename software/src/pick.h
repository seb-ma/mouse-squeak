#pragma once
// Weighted random choice among the files of an action. The weight is written in the file name, just before the
// extension: "meow@3.wav" comes out three times as often as "purr.wav" (weight 1); "@0" disables a file.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Weight of a file name: the digits after the last '@' (0 to 1000), 1 if there is none or if they are not valid
inline uint16_t fileWeight(const char* name) {
  const char* at = strrchr(name, '@');
  const char* dot = strrchr(name, '.');
  if (!at || !dot || dot <= at + 1) return 1;
  uint32_t w = 0;
  for (const char* p = at + 1; p < dot; p++) {
    if (*p < '0' || *p > '9') return 1;
    w = w * 10 + (*p - '0');
    if (w > 1000) return 1;
  }
  return w;
}

// Index of the chosen name, r being any random number; -1 if there is nothing to choose (no file, or all "@0")
template <size_t N, size_t LEN>
int pickWeighted(const char (&names)[N][LEN], int n, uint32_t r) {
  uint32_t total = 0;
  for (int i = 0; i < n; i++) total += fileWeight(names[i]);
  if (!total) return -1;
  r %= total;
  for (int i = 0; i < n; i++) {
    uint16_t w = fileWeight(names[i]);
    if (r < w) return i;
    r -= w;
  }
  return -1;
}
