#pragma once

#include <cstdint>

#include "Elm327Client.h"

class BtClassicManager : public IElmTransport {
public:
    void begin();
    void setTarget(const char* btName, const char* btMac, const char* btPin);
    void requestReconnect();
    void update(uint32_t nowMs);

    const char* btStateStr() const;
    const char* connectedMac() const { return macStr_; }

    bool isConnected() const override;
    bool writeLine(const char* cmd) override;
    int readByte() override;

private:
    static void connectTaskEntry(void* arg);
    void runConnectAttempt();

    char targetName_[33] = "OBDII";
    char targetMac_[18] = "";
    char targetPin_[9] = "1234";
    char macStr_[18] = "";

    volatile bool connected_ = false;
    volatile bool connecting_ = false;
    volatile bool reconnectRequested_ = false;
    uint32_t nextAttemptMs_ = 0;
    uint32_t backoffMs_ = 2000u;
    uint8_t pinAttempt_ = 0;
};
