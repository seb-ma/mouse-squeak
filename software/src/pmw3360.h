#pragma once
#include <Arduino.h>

// PMW3360 optical sensor on the shared SPI bus (mode 3), CS through the expander (GPB7).
namespace Pmw3360 {
bool begin(uint16_t cpi);
bool readMotion(int16_t& dx, int16_t& dy);  // burst read; true if a movement was reported
void setCpi(uint16_t cpi);
}  // namespace Pmw3360
