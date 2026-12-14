#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLESecurity.h>
#include <atomic>
#include "Settings.h"

// Uses the NimBLE API verified with Arduino-ESP32 3.3.10-cn.
namespace Midi {
inline bool verifying=false;
constexpr char SERVICE[] = "03B80E5A-EDE8-4B33-A751-6CE34EC4C700";
constexpr char CHARACTERISTIC[] = "7772E5DB-3868-4112-A1A9-F2669D106BF3";
static_assert(Settings::NOTE_COUNT == 15, "Fifteen target slots required");
inline std::atomic<bool> connected{false}, encrypted{false}, subscribed{false};
inline std::atomic<bool> advertiseAgain{false};
inline std::atomic<uint32_t> epoch{0};
inline BLECharacteristic *characteristic = nullptr;
inline uint32_t observedEpoch = 0;
inline bool active[Settings::NOTE_COUNT] = {};
inline bool probeActive = false;
inline uint8_t probeNote = 0;
inline uint32_t probeStarted = 0;
inline uint32_t noteStarted[Settings::NOTE_COUNT] = {};

class Connections : public BLEServerCallbacks {
  void onConnect(BLEServer *, ble_gap_conn_desc *desc) override {
    encrypted.store(false);
    subscribed.store(false);
    epoch.fetch_add(1);
    connected.store(true);
    BLESecurity::startSecurity(desc->conn_handle);
  }
  void onDisconnect(BLEServer *) override {
    connected.store(false);
    encrypted.store(false);
    subscribed.store(false);
    epoch.fetch_add(1);
    advertiseAgain.store(true);
  }
};
class Security : public BLESecurityCallbacks {
  bool onSecurityRequest() override { return true; }
  void onAuthenticationComplete(ble_gap_conn_desc *desc) override {
    encrypted.store(desc != nullptr && desc->sec_state.encrypted);
  }
};
class Subscription : public BLECharacteristicCallbacks {
  void onSubscribe(BLECharacteristic *, ble_gap_conn_desc *, uint16_t value) override {
    subscribed.store((value & 1) != 0);
  }
};
inline bool ready() {
  return connected.load() && encrypted.load() && subscribed.load();
}
inline void begin() {
  BLEDevice::init(Settings::DEVICE_NAME);
  BLESecurity::setAuthenticationMode(true, false, true);
  BLESecurity::setCapability(ESP_IO_CAP_NONE);
  BLESecurity::setInitEncryptionKey();
  BLESecurity::setRespEncryptionKey();
  BLEDevice::setSecurityCallbacks(new Security());
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new Connections());
  BLEService *service = server->createService(SERVICE);
  characteristic = service->createCharacteristic(
    CHARACTERISTIC, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE_NR |
    BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ_ENC |
    BLECharacteristic::PROPERTY_WRITE_ENC);
  characteristic->setCallbacks(new Subscription());
  service->start();
  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE);
  advertising->setScanResponse(true);
  advertising->start();
  Serial.printf("Advertising %s. Connect in GarageBand Bluetooth MIDI devices.\n",
                Settings::DEVICE_NAME);
}
inline void encode(uint8_t *out, uint8_t status, uint8_t note, uint8_t velocity, uint32_t now) {
  uint16_t stamp = now & 0x1FFF;
  out[0] = 0x80 | (stamp >> 7);
  out[1] = 0x80 | (stamp & 0x7F);
  out[2] = status;
  out[3] = note;
  out[4] = velocity;
}
inline bool send(uint8_t status, uint8_t note, uint8_t velocity, uint32_t now) {
  if (!ready()) return false;
  uint8_t message[5];
  encode(message, status, note, velocity, now);
  characteristic->setValue(message, sizeof(message));
  characteristic->notify();  // Stack submission, not a delivery acknowledgment.
  return true;
}
inline void synchronize() {
  uint32_t current = epoch.load();
  if (current != observedEpoch) {
    observedEpoch = current;
    for (auto &note : active) note = false;
    probeActive = false; // Never replay old events after reconnection.
  }
}
inline bool hit(uint8_t index, uint8_t velocity, uint32_t now) {
  synchronize();
  if (index >= Settings::NOTE_COUNT || !ready()) return false;
  if (Settings::NOTES[index] > 127) return false;
  if (active[index]) {
    send(0x80 | (Settings::MIDI_CHANNEL - 1), Settings::NOTES[index], 0, now);
  }
  if (!send(0x90 | (Settings::MIDI_CHANNEL - 1), Settings::NOTES[index], velocity, now)) return false;
  active[index] = true;
  noteStarted[index] = now;
  return true;
}
inline bool audition(uint8_t note, uint32_t now) {
  synchronize();
  if (probeActive) send(0x80 | (Settings::MIDI_CHANNEL - 1), probeNote, 0, now);
  probeActive = false;
  if (note > 127 || !send(0x90 | (Settings::MIDI_CHANNEL - 1), note, 80, now)) return false;
  probeActive = true;
  probeNote = note;
  probeStarted = now;
  return true;
}
inline void stop(uint32_t now) {
  synchronize();
  if (probeActive) send(0x80 | (Settings::MIDI_CHANNEL - 1), probeNote, 0, now);
  probeActive = false;
  for (int i = 0; i < Settings::NOTE_COUNT; ++i) {
    if (active[i]) send(0x80 | (Settings::MIDI_CHANNEL - 1), Settings::NOTES[i], 0, now);
    active[i] = false;
  }
}
inline void poll(uint32_t now) {
  synchronize();
  if (probeActive && uint32_t(now - probeStarted) >= Settings::NOTE_LENGTH_MS) {
    if (send(0x80 | (Settings::MIDI_CHANNEL - 1), probeNote, 0, now)) probeActive = false;
  }
  if (advertiseAgain.exchange(false) && !connected.load()) {
    BLEDevice::startAdvertising();
    if(!verifying)Serial.println("BLE disconnected; advertising again.");
  }
  for (int i = 0; i < Settings::NOTE_COUNT; ++i) {
    if (active[i] && uint32_t(now - noteStarted[i]) >= Settings::NOTE_LENGTH_MS) {
      if (send(0x80 | (Settings::MIDI_CHANNEL - 1), Settings::NOTES[i], 0, now)) active[i] = false;
    }
  }
}
}
