#include "ble_link.h"

#include <Arduino.h>
#include <BLE.h>
#include <esp_mac.h>

#include <cstring>

namespace {

void fillAddress(const uint8_t salt[6], uint8_t rnd[6]) {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_BT);
    for (int i = 0; i < 6; ++i) {
        rnd[i] = mac[5 - i] ^ salt[i];
    }
    // 上位 2 bit を 11 にして、静的ランダムアドレスにする。
    rnd[5] = static_cast<uint8_t>((rnd[5] & 0x3F) | 0xC0);
}

bool addressMatches(const uint8_t rnd[6]) {
    const BTAddress got = BLE.getAddress();
    const uint8_t* bytes = got.data();
    if (bytes == nullptr) {
        return false;
    }
    return std::memcmp(bytes, rnd, 6) == 0 && got.type() == BTAddress::Random;
}

bool applyAddress(const uint8_t rnd[6], const char* tag) {
    // この core では begin の前だと NotInitialized になる。
    const BTAddress addr(rnd, BTAddress::Random);
    if (!BLE.setOwnAddressType(BTAddress::Random)) {
        Serial.printf("[%s] ble set address type failed\n", tag);
        return false;
    }
    if (!BLE.setOwnAddress(addr)) {
        Serial.printf("[%s] ble set address failed\n", tag);
        return false;
    }
    return true;
}

bool waitUntilIdle() {
    const uint32_t start = millis();
    while ((BLE.isInitialized() || BLE.isEnding()) && millis() - start < 1500) {
        if (BLE.isInitialized() && !BLE.isEnding()) {
            BLE.end();
        }
        delay(20);
    }
    return !BLE.isInitialized() && !BLE.isEnding();
}

}  // namespace

void bleLinkStop() {
    if (BLE.isInitialized() || BLE.isEnding()) {
        if (BLE.isInitialized()) {
            BLE.stopAdvertising();
        }
        BLE.end();
    }
    waitUntilIdle();
}

bool bleLinkBegin(const char* name, const uint8_t salt[6], const char* tag) {
    if (name == nullptr || salt == nullptr || tag == nullptr) {
        return false;
    }
    bleLinkStop();

    uint8_t rnd[6] = {};
    fillAddress(salt, rnd);

    bool began = false;
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (BLE.begin(name)) {
            began = true;
            break;
        }
        delay(40);
        bleLinkStop();
    }
    if (!began) {
        Serial.printf("[%s] ble begin failed\n", tag);
        bleLinkStop();
        return false;
    }

    // begin が既存スタックをそのまま返すと、前のアプリ名が残る。
    if (BLE.getDeviceName() != name) {
        Serial.printf("[%s] ble name stayed %s\n", tag, BLE.getDeviceName().c_str());
        bleLinkStop();
        return false;
    }

    if (!applyAddress(rnd, tag) || !addressMatches(rnd)) {
        Serial.printf("[%s] ble address mismatch, not advertising\n", tag);
        bleLinkStop();
        return false;
    }

    Serial.printf("[%s] ble addr %s name %s\n", tag, BLE.getAddress().toString().c_str(), name);
    return true;
}
