#pragma once
#include <Arduino.h>

// MCP23S17 driver (address 0, opcodes 0x40/0x41).
//
// SPI device selection: NCS_SDCARD = NAND(CS_SDCARD, NCS_EXPANDER) and
// NCS_MOTION = NAND(CS_MOTION, NCS_EXPANDER). A device is therefore selected when its GPBx bit
// is 1 AND NCS_EXPANDER is high. Any transaction with the expander (NCS_EXPANDER low)
// deselects the SD card and the PMW3360: always stay under Bus::Guard during a session.
namespace Expander {
enum class Device : uint8_t { None, Sd, Motion };
enum class MicGain : uint8_t { Db60, Db50, Db40 };
enum class MicAr : uint8_t { Ratio4000, Ratio500, Ratio2000 };

void begin();
void writeReg(uint8_t reg, uint8_t value);
void readRegs(uint8_t reg, uint8_t* buf, size_t n);
uint8_t readGpioA();

void selectDevice(Device d);
void setAmp(bool on);
void setWheelLed(bool on);
void setMicPower(bool on);   // MAX9814: microphone power (~SHDN)
void setMic(MicGain gain, MicAr ar);
}  // namespace Expander
