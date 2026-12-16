#ifndef DOTTIE_NATIVE_TEST

#include "BtClassicManager.h"

#include <BluetoothSerial.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {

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
    const bool changed = (btName && std::strcmp(targetName_, btName) != 0) ||
                         (btMac && std::strcmp(targetMac_, btMac) != 0) ||
                         (btPin && std::strcmp(targetPin_, btPin) != 0);
    copyStr(targetName_, sizeof(targetName_), (btName && btName[0] != '\0') ? btName : "OBDII");
    copyStr(targetMac_, sizeof(targetMac_), btMac ? btMac : "");
    copyStr(targetPin_, sizeof(targetPin_), (btPin && btPin[0] != '\0') ? btPin : "1234");
    if (changed) {
        pinAttempt_ = 0;
        requestReconnect();
    }
}

void BtClassicManager::requestReconnect() {
    reconnectRequested_ = true;
    backoffMs_ = 2000u;
    nextAttemptMs_ = 0;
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

    const char* activePin = (pinAttempt_ % 2 == 0) ? targetPin_ : "0000";
    gSerialBt.setPin(activePin);

    bool ok = false;
    uint8_t mac[6]{};
    if (parseMac(targetMac_, mac)) {
        ok = gSerialBt.connect(mac);
        if (ok) {
            copyStr(macStr_, sizeof(macStr_), targetMac_);
        }
    } else {
        ok = gSerialBt.connect(targetName_);
        if (!ok) {
            for (const char* alt : kFallbackNames) {
                if (std::strcmp(alt, targetName_) == 0) continue;
                if (gSerialBt.connect(alt)) {
                    ok = true;
                    break;
                }
            }
        }
    }

    connected_ = ok;
    if (ok) {
        backoffMs_ = 2000u;
    } else {
        ++pinAttempt_;
        if (backoffMs_ == 2000u) backoffMs_ = 5000u;
        else backoffMs_ = 10000u;
    }
    nextAttemptMs_ = millis() + backoffMs_;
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
