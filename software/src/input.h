#pragma once
// Buttons, wheel and motion sensor: reads the expander (INTA interrupt) and the PMW3360,
// sends the BLE reports and feeds the listener (Reactions).
namespace Input {
void begin();
}
