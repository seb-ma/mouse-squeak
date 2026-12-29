#pragma once
// Lock of the shared SPI bus (expander, PMW3360, SD card). Recursive.
namespace Bus {
void begin();
void lock();
void unlock();
struct Guard {
  Guard() { lock(); }
  ~Guard() { unlock(); }
};
}  // namespace Bus
