#include "sdcard.h"
#include <SPI.h>
#include "bus.h"
#include "config.h"
#include "expander.h"

// SD_CHIP_SELECT_MODE=2 (platformio.ini): SdFat calls these functions instead of driving a pin.
// The real CS is managed by Storage::lock()/unlock() through the expander, so here: nothing to do.
void sdCsInit(SdCsPin_t) {}
void sdCsWrite(SdCsPin_t, bool) {}

namespace {
SdFs sd;
bool mounted = false;
}  // namespace

namespace Storage {

void lock() {
  Bus::lock();
  Expander::selectDevice(Expander::Device::Sd);
}

void unlock() {
  Expander::selectDevice(Expander::Device::None);
  Bus::unlock();
}

SdFs& fs() { return sd; }
bool ready() { return mounted; }

bool begin() {
  Bus::Guard g;
  // 80 clock pulses with the card not selected (CS_SDCARD = 0) before selecting it
  Expander::selectDevice(Expander::Device::None);
  SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (int i = 0; i < 10; i++) SPI.transfer(0xFF);
  SPI.endTransaction();

  Expander::selectDevice(Expander::Device::Sd);
  mounted = sd.begin(SdSpiConfig(0, SHARED_SPI, SD_SCK_MHZ(16), &SPI));
  Expander::selectDevice(Expander::Device::None);
  LOG("SD: %s\n", mounted ? "mounted" : "missing or unreadable");
  return mounted;
}

}  // namespace Storage
