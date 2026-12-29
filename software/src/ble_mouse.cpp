#include "ble_mouse.h"
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "config.h"
#include "led.h"
#include "reactions.h"

namespace {
// Report 1: buttons (3 bits + 5 of padding), 16-bit X and Y, 8-bit wheel
const uint8_t REPORT_MAP[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x02,        // Usage (Mouse)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)
    0x09, 0x01,        //   Usage (Pointer)
    0xA1, 0x00,        //   Collection (Physical)
    0x05, 0x09,        //     Usage Page (Buttons)
    0x19, 0x01, 0x29, 0x03, //   Usage Min/Max (1..3)
    0x15, 0x00, 0x25, 0x01, //   Logical Min/Max (0..1)
    0x95, 0x03, 0x75, 0x01, //   3 x 1 bit
    0x81, 0x02,        //     Input (Data, Var, Abs)
    0x95, 0x01, 0x75, 0x05, //   5 bits of padding
    0x81, 0x03,        //     Input (Const)
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x09, 0x30, 0x09, 0x31, //   Usage X, Y
    0x16, 0x01, 0x80,  //     Logical Min (-32767)
    0x26, 0xFF, 0x7F,  //     Logical Max (32767)
    0x75, 0x10, 0x95, 0x02, //   2 x 16 bits
    0x81, 0x06,        //     Input (Data, Var, Rel)
    0x09, 0x38,        //     Usage (Wheel)
    0x15, 0x81, 0x25, 0x7F, //   Logical Min/Max (-127..127)
    0x75, 0x08, 0x95, 0x01, //   1 x 8 bits
    0x81, 0x06,        //     Input (Data, Var, Rel)
    0xC0,              //   End Collection
    0xC0               // End Collection
};

NimBLEServer* server = nullptr;
NimBLECharacteristic* input = nullptr;
NimBLEHIDDevice* hid = nullptr;
volatile bool isConnected = false;
volatile uint16_t connHandle = 0;
volatile bool quiet = false;      // deliberate stop (sleep): no "disconnected" event
volatile bool linkUp = false;     // a link exists (even before the end of pairing)
volatile uint32_t linkAt = 0;     // start of this link
volatile uint32_t pairingUntil = 0;
volatile bool newBond = false;    // a computer has just been remembered (green LED in tick())

// A link which does not get encrypted (curious phone, test application) would block advertising
constexpr int32_t UNPAIRED_LINK_MS = 10000;
constexpr int32_t UNPAIRED_LINK_PAIRING_MS = 30000;  // window open: time to accept on the computer

constexpr int MAX_HOSTS = CONFIG_BT_NIMBLE_MAX_BONDS;

// Computers remembered at connection time. Read and written by the NimBLE task only (callbacks): no lock.
uint8_t bondedAtConnect[MAX_HOSTS][6];
int nBondedAtConnect = 0;

void snapshotBonds() {
  nBondedAtConnect = min(NimBLEDevice::getNumBonds(), MAX_HOSTS);
  for (int i = 0; i < nBondedAtConnect; i++) memcpy(bondedAtConnect[i], NimBLEDevice::getBondedAddress(i).getVal(), 6);
}

bool wasBondedAtConnect(const NimBLEAddress& a) {
  for (int i = 0; i < nBondedAtConnect; i++)
    if (!memcmp(bondedAtConnect[i], a.getVal(), 6)) return true;
  return false;
}

// Address as it is stored (its type may differ from the one of the link); false if absent
bool findBond(const NimBLEAddress& a, NimBLEAddress& stored) {
  int n = NimBLEDevice::getNumBonds();
  for (int i = 0; i < n; i++) {
    stored = NimBLEDevice::getBondedAddress(i);
    if (!memcmp(stored.getVal(), a.getVal(), 6)) return true;
  }
  return false;
}

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    snapshotBonds();
    bool known = wasBondedAtConnect(info.getIdAddress());
    if (linkUp && known) {
      // Pairing window open and already connected: a remembered computer does not take the place, otherwise two
      // known computers would push each other out until the end of the window.
      s->disconnect(info.getConnHandle());
      if (BleMouse::pairingOpen()) NimBLEDevice::startAdvertising();
      return;
    }
    // one computer at a time: the new one replaces the old one
    for (uint16_t h : s->getPeerDevices())
      if (h != info.getConnHandle()) s->disconnect(h);
    isConnected = false;  // until this link is encrypted
    connHandle = info.getConnHandle();
    linkAt = millis();
    linkUp = true;
    // 7.5 to 15 ms interval for a responsive pointer
    s->updateConnParams(info.getConnHandle(), 6, 12, 0, 400);
    LOG("BLE: link established (%d remembered computer(s))\n", nBondedAtConnect);
    // The connection stopped advertising: restart it so that the new computer finds the mouse
    if (known && BleMouse::pairingOpen()) NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(NimBLEConnInfo& info) override {
    if (!info.isEncrypted()) {
      server->disconnect(info.getConnHandle());
      return;
    }
    if (info.getConnHandle() != connHandle) return;
    // NimBLE stores the key before this call: a new pairing is therefore recognised here
    if (!wasBondedAtConnect(info.getIdAddress())) {
      NimBLEAddress stored;
      bool bonded = findBond(info.getIdAddress(), stored);
      if (!BleMouse::pairingOpen()) {  // unknown computer outside the window: rejected before any report
        if (bonded) NimBLEDevice::deleteBond(stored);
        server->disconnect(info.getConnHandle());
        LOG("BLE: pairing refused (window closed)\n");
        return;
      }
      if (bonded) {
        snapshotBonds();
        pairingUntil = 0;  // only one pairing per window
        newBond = true;
      }
    } else if (BleMouse::pairingOpen()) {
      NimBLEDevice::startAdvertising();  // known, but not recognised at connection (private address); no effect if already active
    }
    if (!isConnected) {
      isConnected = true;
      LOG("BLE: connected\n");
      Reactions::trigger(Reactions::Action::Connected);
    }
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int reason) override {
    if (info.getConnHandle() != connHandle) return;  // an old computer which was replaced, or a rejected one
    bool was = isConnected;
    isConnected = false;
    linkUp = false;
    LOG("BLE: disconnected (%d)\n", reason);
    if (was && !quiet) Reactions::trigger(Reactions::Action::Disconnected);
    // NimBLE does not restart advertising on its own. Only do it for the current link: after a
    // computer has been replaced (return above), the old one must not be able to reconnect.
    if (!quiet) NimBLEDevice::startAdvertising();
  }
};
ServerCallbacks callbacks;

// Pairing memory full: by default NimBLE forgets the oldest computer. Outside the pairing
// window, refuse the write so that an unknown device does not evict a remembered computer.
class DeviceCallbacks : public NimBLEDeviceCallbacks {
  int onStoreStatus(struct ble_store_status_event* event, void* arg) override {
    // keys only: notification subscriptions (CCCD) keep the default behaviour
    bool isKey = event->event_code == BLE_STORE_EVENT_OVERFLOW &&
                 (event->overflow.obj_type == BLE_STORE_OBJ_TYPE_OUR_SEC ||
                  event->overflow.obj_type == BLE_STORE_OBJ_TYPE_PEER_SEC);
    if (isKey && !BleMouse::pairingOpen()) return BLE_HS_ESTORE_CAP;
    return NimBLEDeviceCallbacks::onStoreStatus(event, arg);
  }
};
DeviceCallbacks deviceCallbacks;
}  // namespace

namespace BleMouse {

void begin(const char* deviceName) {
  quiet = false;
  NimBLEDevice::init(deviceName);
  NimBLEDevice::setDeviceCallbacks(&deviceCallbacks);
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM, secure connection
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setPower(-3);

  server = NimBLEDevice::createServer();
  server->setCallbacks(&callbacks, false);  // static object: deinit() must not destroy it
  hid = new NimBLEHIDDevice(server);
  input = hid->getInputReport(1);
  hid->setManufacturer("Squeak");
  hid->setPnp(0x02, 0x303A, 0x8001, 0x0100);
  hid->setHidInfo(0x00, 0x01);
  hid->setReportMap((uint8_t*)REPORT_MAP, sizeof(REPORT_MAP));
  hid->setBatteryLevel(100);

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setAppearance(0x03C2);  // mouse
  adv->addServiceUUID(hid->getHidService()->getUUID());
  adv->setName(deviceName);    // NimBLE-Arduino 2.x no longer adds it on its own; fits in the advertisement (25 bytes out of 31)
  server->start();
  adv->start();
}

void end() {
  quiet = true;
  isConnected = false;
  linkUp = false;
  pairingUntil = 0;
  NimBLEDevice::deinit(true);  // also cuts the connection and advertising; pairings stay in flash memory
  delete hid;
  hid = nullptr;
  server = nullptr;
  input = nullptr;
}

bool connected() { return isConnected; }

bool send(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel) {
  if (!isConnected) return true;  // nothing to send: do not accumulate
  uint8_t r[6] = {buttons, (uint8_t)(dx & 0xFF), (uint8_t)((dx >> 8) & 0xFF),
                  (uint8_t)(dy & 0xFF), (uint8_t)((dy >> 8) & 0xFF), (uint8_t)wheel};
  input->setValue(r, sizeof(r));  // for a computer which would read the report
  // With the data and the link: each report is sent as is. notify() alone only marks the value as
  // modified, two close reports would be merged, and a failure would not be reported.
  return input->notify(r, sizeof(r), connHandle);
}

bool pairingOpen() { return (int32_t)(pairingUntil - millis()) > 0; }
int bondCount() { return NimBLEDevice::getNumBonds(); }

void openPairing(uint32_t ms) {
  // memory full: the oldest computer is forgotten to make room
  if (NimBLEDevice::getNumBonds() >= MAX_HOSTS) NimBLEDevice::deleteBond(NimBLEDevice::getBondedAddress(0));
  // The current computer stays connected (disconnected, it would come back at once); the new one will replace it
  pairingUntil = millis() + ms;
  LOG("BLE: pairing open %lu ms\n", (unsigned long)ms);
  NimBLEDevice::getAdvertising()->start();
}

void eraseBonds() {
  LOG("BLE: pairings erased\n");
  pairingUntil = 0;
  NimBLEDevice::deleteAllBonds();
  if (linkUp) server->disconnect(connHandle);
  NimBLEDevice::getAdvertising()->start();
}

void tick() {
  static bool wasOpen = false;
  bool open = pairingOpen();
  if (newBond) {
    newBond = false;
    Led::flash(0x00FF00, 1000);
    LOG("BLE: new computer remembered (%d)\n", bondCount());
  }
  if (wasOpen && !open && linkUp) {
    // End of the window while staying connected: stop advertising, an unknown device would cut the link
    NimBLEDevice::getAdvertising()->stop();
    if (!linkUp) NimBLEDevice::startAdvertising();  // disconnected in the meantime
  }
  wasOpen = open;
  // signed difference: linkAt is written by the other core and may be more recent than millis() read here
  if (linkUp && !isConnected && (int32_t)(millis() - linkAt) > (open ? UNPAIRED_LINK_PAIRING_MS : UNPAIRED_LINK_MS)) {
    LOG("BLE: link never paired, cut\n");
    linkAt = millis();
    server->disconnect(connHandle);
  }
}

}  // namespace BleMouse
