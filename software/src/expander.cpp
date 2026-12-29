#include "expander.h"
#include <SPI.h>
#include "bus.h"
#include "config.h"

namespace {
// Registers (IOCON.BANK = 0)
constexpr uint8_t IODIRA = 0x00, IODIRB = 0x01, GPINTENA = 0x04, INTCONA = 0x08, IOCON = 0x0A,
                  GPPUA = 0x0C, GPIOA = 0x12, OLATB = 0x15;

// Image of the B registers, to change one bit without reading the chip again
uint8_t olatb = 0;
uint8_t iodirb = 0;

constexpr uint8_t OUT_MASK = GpbBit::MIC_SHDN | GpbBit::ACT_AMP | GpbBit::LD_VDD | GpbBit::CS_SDCARD | GpbBit::CS_MOTION;
constexpr uint8_t CS_BITS = GpbBit::CS_SDCARD | GpbBit::CS_MOTION;

uint8_t latchedCs = 0;  // CS bits currently present on the chip

// The PMW3360 works in SPI mode 3 (clock high at rest), the SD card in mode 0. Changing the rest
// level while a device is selected would make it count a spurious edge. Writes which (de)select
// the sensor are therefore done in mode 3 (the MCP23S17 accepts modes 0 and 3), and,
// as long as nothing is selected, a dummy byte puts the clock at the right level.
void startTransaction(uint8_t nextCs) {
  bool motion = (latchedCs | nextCs) & GpbBit::CS_MOTION;
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, motion ? SPI_MODE3 : SPI_MODE0));
  if (!latchedCs) SPI.transfer(0xFF);
}
}  // namespace

namespace Expander {

void writeReg(uint8_t reg, uint8_t value) {
  Bus::Guard g;
  uint8_t nextCs = reg == OLATB ? (value & CS_BITS) : latchedCs;
  startTransaction(nextCs);
  digitalWrite(Pin::NCS_EXPANDER, LOW);
  SPI.transfer(0x40);
  SPI.transfer(reg);
  SPI.transfer(value);
  digitalWrite(Pin::NCS_EXPANDER, HIGH);
  SPI.endTransaction();
  latchedCs = nextCs;
}

void readRegs(uint8_t reg, uint8_t* buf, size_t n) {
  Bus::Guard g;
  startTransaction(latchedCs);
  digitalWrite(Pin::NCS_EXPANDER, LOW);
  SPI.transfer(0x41);
  SPI.transfer(reg);
  for (size_t i = 0; i < n; i++) buf[i] = SPI.transfer(0);
  digitalWrite(Pin::NCS_EXPANDER, HIGH);
  SPI.endTransaction();
}

uint8_t readGpioA() {
  uint8_t v;
  readRegs(GPIOA, &v, 1);
  return v;
}

void begin() {
  Bus::Guard g;
  olatb = 0;                   // no device selected, amplifier and wheel LED off
  iodirb = (uint8_t)~OUT_MASK; // GPB1 unused, GPB4/5 (microphone) in high impedance
  writeReg(IOCON, 0x00);
  writeReg(OLATB, olatb);
  writeReg(IODIRB, iodirb);
  writeReg(IODIRA, 0xFF);
  // Pull-ups on the buttons, MOTION_IT and the unconnected pin GPA7; not on the wheel
  writeReg(GPPUA, 0xFF & ~(GpaBit::SCROLL_A | GpaBit::SCROLL_B));
  writeReg(INTCONA, 0x00);     // interrupt on change compared to the previous value
  writeReg(GPINTENA, 0x7F);    // GPA0..GPA6 (GPA7 not connected)
  readGpioA();                 // clears a possible interrupt
}

void selectDevice(Device d) {
  uint8_t next = olatb & ~(GpbBit::CS_SDCARD | GpbBit::CS_MOTION);
  if (d == Device::Sd) next |= GpbBit::CS_SDCARD;
  if (d == Device::Motion) next |= GpbBit::CS_MOTION;
  if (next == olatb) return;
  olatb = next;
  writeReg(OLATB, olatb);  // the CS of the device goes low when NCS_EXPANDER goes back up
}

static void setBit(uint8_t bit, bool on) {
  Bus::Guard g;
  uint8_t next = on ? (olatb | bit) : (olatb & ~bit);
  if (next == olatb) return;
  olatb = next;
  writeReg(OLATB, olatb);
}

void setAmp(bool on) { setBit(GpbBit::ACT_AMP, on); }
void setWheelLed(bool on) { setBit(GpbBit::LD_VDD, on); }
void setMicPower(bool on) { setBit(GpbBit::MIC_SHDN, on); }

// GAIN and A/R of the MAX9814: VDD, GND or high impedance (expander pin as input)
static void setTriState(uint8_t bit, int level) {  // -1 = high impedance
  Bus::Guard g;
  if (level < 0) {
    iodirb |= bit;
  } else {
    iodirb &= ~bit;
    olatb = level ? (olatb | bit) : (olatb & ~bit);
    writeReg(OLATB, olatb);
  }
  writeReg(IODIRB, iodirb);
}

void setMic(MicGain gain, MicAr ar) {
  // GAIN: VDD = 40 dB, GND = 50 dB, floating = 60 dB. A/R: VDD = 1:2000, GND = 1:500, floating = 1:4000
  setTriState(GpbBit::MIC_GAIN, gain == MicGain::Db40 ? 1 : gain == MicGain::Db50 ? 0 : -1);
  setTriState(GpbBit::MIC_AR, ar == MicAr::Ratio2000 ? 1 : ar == MicAr::Ratio500 ? 0 : -1);
}

}  // namespace Expander
