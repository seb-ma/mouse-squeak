#pragma once
#include <stdint.h>

// Burst detection: events of variable weight (a notch, a click, sensor counts) which reach a
// threshold in less than windowMs. The window is sliding. Very close events (less than
// 1/30 of the window) share a slot: the memory therefore covers the whole window, whatever their pace
// (the sensor is read several times per millisecond during a movement).
struct BurstDetector {
  static constexpr int CAPACITY = 32;
  uint32_t at[CAPACITY] = {};
  uint32_t weight[CAPACITY] = {};
  int head = 0, count = 0;

  // true when the sum of the weights of the window reaches threshold; the counter then starts again from zero
  bool feed(uint32_t now, uint32_t w, uint32_t threshold, uint32_t windowMs) {
    if (!w) return false;
    int last = (head - 1 + CAPACITY) % CAPACITY;
    if (count && now - at[last] < (windowMs + 29) / 30) {
      weight[last] += w;
    } else {
      at[head] = now;
      weight[head] = w;
      head = (head + 1) % CAPACITY;
      if (count < CAPACITY) count++;
    }
    uint32_t sum = 0;
    for (int i = 1; i <= count; i++) {
      int k = (head - i + CAPACITY) % CAPACITY;
      if (now - at[k] >= windowMs) break;
      sum += weight[k];
    }
    if (sum < threshold) return false;
    count = 0;
    return true;
  }
};
