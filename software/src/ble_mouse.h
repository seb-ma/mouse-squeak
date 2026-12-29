#pragma once
#include <Arduino.h>

// Bluetooth Low Energy mouse (HID over GATT), "Just Works" pairing with bonding.
//
// Several computers can be remembered (CONFIG_BT_NIMBLE_MAX_BONDS, 3 by default). A new computer
// can only pair during the window opened by openPairing(); outside of it, any new pairing is
// destroyed and the connection cut. Remembered computers reconnect freely.
// Only one computer is connected at a time, and the mouse stops advertising while it is. During the pairing
// window, it advertises even when connected: the new computer then replaces the old one.
namespace BleMouse {
constexpr uint8_t BTN_LEFT = 1, BTN_RIGHT = 2, BTN_MIDDLE = 4;

void begin(const char* deviceName);
void end();           // stops all Bluetooth (sleep); begin() restarts it
bool connected();
bool send(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel);  // false = not sent, to send again

void openPairing(uint32_t ms);  // opens the pairing window; a slot is freed if the memory is full
bool pairingOpen();
void eraseBonds();              // forgets all computers and disconnects
int bondCount();
void tick();                    // to call regularly (end of window, links never paired)
}  // namespace BleMouse
