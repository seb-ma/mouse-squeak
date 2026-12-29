#pragma once
#include <SdFat.h>

// MicroSD card over SPI on the shared bus. Its CS goes through the expander (see expander.h):
// any use of fs() must be done under Storage::Guard.
namespace Storage {
bool begin();
bool ready();
SdFs& fs();
void lock();
void unlock();
struct Guard {
  Guard() { lock(); }
  ~Guard() { unlock(); }
};
}  // namespace Storage
