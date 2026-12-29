#include "pmw3360.h"
#include <SPI.h>
#include "bus.h"
#include "config.h"
#include "expander.h"

// The firmware blob (SROM) of the PMW3360 cannot be redistributed here: see README.md.
// If present (src/srom_3360.h defining const uint8_t SROM_3360[]), it is loaded at boot.
#if __has_include("srom_3360.h")
#include "srom_3360.h"
#define HAVE_SROM 1
#endif

namespace {
constexpr uint8_t REG_PRODUCT_ID = 0x00, REG_MOTION = 0x02, REG_CONFIG1 = 0x0F, REG_CONFIG2 = 0x10,
                  REG_SROM_ENABLE = 0x13, REG_SROM_ID = 0x2A, REG_POWER_UP_RESET = 0x3A,
                  REG_SHUTDOWN = 0x3B, REG_INV_PRODUCT_ID = 0x3F, REG_MOTION_BURST = 0x50,
                  REG_SROM_LOAD_BURST = 0x62;

const SPISettings spiSettings(2000000, MSBFIRST, SPI_MODE3);

// Each call assumes that Bus::lock() is held by the caller. Selection (a write to the expander)
// is always done OUTSIDE of an SPI transaction: the SPI lock of the Arduino core is not recursive.
void csLow() { Expander::selectDevice(Expander::Device::Motion); }
void csHigh() { Expander::selectDevice(Expander::Device::None); }

uint8_t readReg(uint8_t reg) {
  csLow();
  SPI.beginTransaction(spiSettings);
  SPI.transfer(reg & 0x7F);
  delayMicroseconds(160);
  uint8_t v = SPI.transfer(0);
  delayMicroseconds(1);
  SPI.endTransaction();
  csHigh();
  delayMicroseconds(20);
  return v;
}

void writeReg(uint8_t reg, uint8_t value) {
  csLow();
  SPI.beginTransaction(spiSettings);
  SPI.transfer(reg | 0x80);
  SPI.transfer(value);
  delayMicroseconds(35);
  SPI.endTransaction();
  csHigh();
  delayMicroseconds(145);
}

#ifdef HAVE_SROM
bool uploadSrom() {
  writeReg(REG_CONFIG2, 0x00);  // no rest mode while loading
  writeReg(REG_SROM_ENABLE, 0x1D);
  delay(10);
  writeReg(REG_SROM_ENABLE, 0x18);
  csLow();
  SPI.beginTransaction(spiSettings);
  SPI.transfer(REG_SROM_LOAD_BURST | 0x80);
  delayMicroseconds(15);
  for (size_t i = 0; i < sizeof(SROM_3360); i++) {
    SPI.transfer(SROM_3360[i]);
    delayMicroseconds(15);
  }
  SPI.endTransaction();
  csHigh();
  delayMicroseconds(200);
  uint8_t id = readReg(REG_SROM_ID);
  LOG("PMW3360: SROM id 0x%02X\n", id);
  writeReg(REG_CONFIG2, 0x20);  // Rest_En: automatic rest mode (default value of the sensor, useful on battery)
  return id != 0;
}
#endif
}  // namespace

namespace Pmw3360 {

void setCpi(uint16_t cpi) {
  if (cpi < 100) cpi = 100;
  if (cpi > 12000) cpi = 12000;
  Bus::Guard g;
  writeReg(REG_CONFIG1, (uint8_t)(cpi / 100 - 1));
}

bool begin(uint16_t cpi) {
  Bus::Guard g;
  csHigh();
  delay(3);
  writeReg(REG_SHUTDOWN, 0xB6);
  delay(300);
  csHigh();
  delayMicroseconds(40);
  writeReg(REG_POWER_UP_RESET, 0x5A);
  delay(50);
  for (uint8_t r = REG_MOTION; r <= REG_MOTION + 4; r++) readReg(r);  // empties the motion registers

  uint8_t pid = readReg(REG_PRODUCT_ID);
  uint8_t inv = readReg(REG_INV_PRODUCT_ID);
  LOG("PMW3360: product id 0x%02X (expected 0x42), inverse 0x%02X (expected 0xBD)\n", pid, inv);
  if (pid != 0x42 || inv != 0xBD) return false;

#ifdef HAVE_SROM
  if (!uploadSrom()) LOG("PMW3360: SROM loading failed\n");
#else
  LOG("PMW3360: no srom_3360.h, running without firmware blob\n");
#endif
  setCpi(cpi);
  writeReg(REG_MOTION_BURST, 0x00);  // arms burst mode
  return true;
}

bool readMotion(int16_t& dx, int16_t& dy) {
  uint8_t b[12];
  Bus::Guard g;
  csLow();
  SPI.beginTransaction(spiSettings);
  SPI.transfer(REG_MOTION_BURST);
  delayMicroseconds(35);
  SPI.transferBytes(nullptr, b, sizeof(b));
  SPI.endTransaction();
  csHigh();
  delayMicroseconds(5);
  if (!(b[0] & 0x80)) return false;  // no movement
  dx = (int16_t)((b[3] << 8) | b[2]);
  dy = (int16_t)((b[5] << 8) | b[4]);
  return true;
}

}  // namespace Pmw3360
