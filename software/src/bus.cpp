#include "bus.h"
#include <Arduino.h>
#include <SPI.h>
#include "config.h"

namespace {
SemaphoreHandle_t mutex = nullptr;
}

namespace Bus {
void begin() {
  mutex = xSemaphoreCreateRecursiveMutex();
  pinMode(Pin::NCS_EXPANDER, OUTPUT);
  digitalWrite(Pin::NCS_EXPANDER, HIGH);
  SPI.begin(Pin::SCLK, Pin::MISO, Pin::MOSI, -1);
}
void lock() { xSemaphoreTakeRecursive(mutex, portMAX_DELAY); }
void unlock() { xSemaphoreGiveRecursive(mutex); }
}  // namespace Bus
