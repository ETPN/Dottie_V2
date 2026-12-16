#ifndef DOTTIE_NATIVE_TEST

#include "BtClassicManager.h"

#include <BluetoothSerial.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include <freertos/task.h>

namespace {

portMUX_TYPE gBtMux = portMUX_INITIALIZER_UNLOCKED;
BluetoothSerial gSerialBt;
constexpr const char* kFallbackNames[] = {"OBDII", "OBD-II", "V-LINK", "ELM327", "OBD2"};

bool parseMac(const char* s, uint8_t out[6]) {
    if (s == nullptr || std::strlen(s) < 17) return false;
    unsigned int b[6]{};
    if (std::sscanf(s, "%02x:%02x:%02x:%02x:%02x:%02x",
                    &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        out[i] = static_cast<uint8_t>(b[i]);
    }
    return true;
}

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dstSize == 0) return;
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    std::strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

}  // namespace

void BtClassicManager::begin() {
    gSerialBt.begin("DottieOBD", true);
    nextAttemptMs_ = 0;
    backoffMs_ = 2000u;
}

void BtClassicManager::setTarget(const char* btName, const char* btMac, const char* btPin) {
    const char* n = (btName && btName[0] != '\0') ? btName : "OBDII";
    const char* m = btMac ? btMac : "";
    const char* p = (btPin && btPin[0] != '\0') ? btPin : "1234";
    bool changed = false;
    portENTER_CRITICAL(&gBtMux);
    changed = (std::strcmp(targetName_, n) != 0) ||
              (std::strcmp(targetMac_, m) != 0) ||
              (std::strcmp(targetPin_, p) != 0);
    copyStr(targetName_, sizeof(targetName_), n);
    copyStr(targetMac_, sizeof(targetMac_), m);
    copyStr(targetPin_, sizeof(targetPin_), p);
    if (changed) {
        pinAttempt_ = 0;
        reconnectRequested_ = true;
        backoffMs_ = 2000u;
        nextAttemptMs_ = 0;
    }
    portEXIT_CRITICAL(&gBtMux);
}

void BtClassicManager::requestReconnect() {
    portENTER_CRITICAL(&gBtMux);
    reconnectRequested_ = true;
    backoffMs_ = 2000u;
    nextAttemptMs_ = 0;
    portEXIT_CRITICAL(&gBtMux);
}

const char* BtClassicManager::btStateStr() const {
    if (connected_) return "up";
    if (connecting_) return "conn";
    return "scan";
}

bool BtClassicManager::isConnected() const {
    return connected_ && gSerialBt.connected();
}

bool BtClassicManager::writeLine(const char* cmd) {
    if (!isConnected() || cmd == nullptr) return false;
    gSerialBt.print(cmd);
    gSerialBt.print('\r');
    return true;
}

int BtClassicManager::readByte() {
    if (!isConnected()) return -1;
    if (gSerialBt.available() <= 0) return -1;
    return gSerialBt.read();
}

void BtClassicManager::connectTaskEntry(void* arg) {
    auto* self = static_cast<BtClassicManager*>(arg);
    self->runConnectAttempt();
    self->connecting_ = false;
    vTaskDelete(nullptr);
}

void BtClassicManager::runConnectAttempt() {
    if (gSerialBt.connected()) {
        gSerialBt.disconnect();
        delay(100);
    }

    char localName[33]{};
    char localMac[18]{};
    char localPin[9]{};
    uint8_t localAttempt = 0;
    portENTER_CRITICAL(&gBtMux);
    copyStr(localName, sizeof(localName), targetName_);
    copyStr(localMac, sizeof(localMac), targetMac_);
    copyStr(localPin, sizeof(localPin), targetPin_);
    localAttempt = pinAttempt_;
    portEXIT_CRITICAL(&gBtMux);

    const char* activePin = (localAttempt % 2 == 0) ? localPin : "0000";
    gSerialBt.setPin(activePin);

    bool ok = false;
    uint8_t mac[6]{};
    if (parseMac(localMac, mac)) {
        ok = gSerialBt.connect(mac);
        if (ok) {
            portENTER_CRITICAL(&gBtMux);
            copyStr(macStr_, sizeof(macStr_), localMac);
            portEXIT_CRITICAL(&gBtMux);
        }
    } else {
        ok = gSerialBt.connect(localName);
        if (!ok) {
            for (const char* alt : kFallbackNames) {
                if (reconnectRequested_) break;
                if (std::strcmp(alt, localName) == 0) continue;
                if (gSerialBt.connect(alt)) {
                    ok = true;
                    break;
                }
            }
        }
    }

    connected_ = ok;
    portENTER_CRITICAL(&gBtMux);
    if (ok) {
        backoffMs_ = 2000u;
    } else {
        ++pinAttempt_;
        if (backoffMs_ == 2000u) backoffMs_ = 5000u;
        else backoffMs_ = 10000u;
    }
    if (!reconnectRequested_) {
        nextAttemptMs_ = millis() + backoffMs_;
    }
    portEXIT_CRITICAL(&gBtMux);
}

void BtClassicManager::update(uint32_t nowMs) {
    if (reconnectRequested_ && !connecting_) {
        reconnectRequested_ = false;
        if (gSerialBt.connected()) {
            gSerialBt.disconnect();
        }
        connected_ = false;
    }

    if (connected_ && !gSerialBt.connected()) {
        connected_ = false;
        nextAttemptMs_ = nowMs + backoffMs_;
    }

    if (!connected_ && !connecting_ && static_cast<int32_t>(nowMs - nextAttemptMs_) >= 0) {
        connecting_ = true;
        xTaskCreatePinnedToCore(connectTaskEntry, "bt_conn", 4096, this, 1, nullptr, 0);
    }
}

#endif
