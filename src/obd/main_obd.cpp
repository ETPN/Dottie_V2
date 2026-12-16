#ifndef DOTTIE_NATIVE_TEST

#include <Arduino.h>
#include <cstring>

#include "BtClassicManager.h"
#include "Elm327Client.h"
#include "ObdUartBridge.h"

namespace {

constexpr uint8_t kUartRxPin = 16;
constexpr uint8_t kUartTxPin = 17;
constexpr uint8_t kStatusLedPin = 2;

BtClassicManager gBt;
Elm327Client gElm;
ObdUartBridge gUart;
bool gCfgApplied = false;

void updateStatusLed(uint32_t nowMs, ElmState elmState, bool btConnected, bool hasDtcs) {
    bool ledOn = false;
    if (elmState == ElmState::Ready) {
        if (hasDtcs) {
            const uint32_t phase = nowMs % 1500u;
            ledOn = (phase < 120u) || (phase >= 240u && phase < 360u);
        } else {
            ledOn = true;
        }
    } else if (btConnected || elmState == ElmState::Init) {
        ledOn = ((nowMs / 125u) % 2u) == 0u;  // 4 Hz fast blink
    } else {
        ledOn = ((nowMs / 500u) % 2u) == 0u;  // 1 Hz slow blink
    }
    digitalWrite(kStatusLedPin, ledOn ? HIGH : LOW);
}

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dstSize == 0) return;
    std::strncpy(dst, src ? src : "", dstSize - 1);
    dst[dstSize - 1] = '\0';
}

}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(kStatusLedPin, OUTPUT);
    digitalWrite(kStatusLedPin, LOW);

    gUart.begin(kUartRxPin, kUartTxPin);
    gBt.begin();
    gElm.begin(gBt);
}

void loop() {
    const uint32_t nowMs = millis();

    gBt.update(nowMs);
    gElm.update(nowMs);

    ObdCfgMsg cfg{};
    if (gUart.consumeCfg(cfg)) {
        gElm.setWantedPid(cfg.pid);
        gElm.setTankCapacityL(cfg.tankL);
        gBt.setTarget(cfg.btName, cfg.btMac, cfg.btPin);
        gCfgApplied = true;
    }

    ObdCmdMsg cmd{};
    if (gUart.consumeCmd(cmd)) {
        if (std::strcmp(cmd.op, "clear_dtc") == 0) {
            gElm.requestClearDtc();
        } else if (std::strcmp(cmd.op, "scan_dtc") == 0) {
            gElm.requestScanDtc();
        } else if (std::strcmp(cmd.op, "reconnect_bt") == 0) {
            gBt.requestReconnect();
            ObdAckMsg ack{};
            copyStr(ack.op, sizeof(ack.op), "reconnect_bt");
            ack.ok = true;
            copyStr(ack.msg, sizeof(ack.msg), "Reconnecting BT");
            gUart.sendAck(ack);
        } else if (std::strcmp(cmd.op, "reset_trip") == 0) {
            gElm.resetTrip();
            ObdAckMsg ack{};
            copyStr(ack.op, sizeof(ack.op), "reset_trip");
            ack.ok = true;
            copyStr(ack.msg, sizeof(ack.msg), "Trip Reset");
            gUart.sendAck(ack);
        }
    }

    ObdPidMsg pid{};
    if (gElm.consumePidEvent(pid)) {
        gUart.sendPid(pid);
    }

    ObdDtcMsg dtc{};
    if (gElm.consumeDtcEvent(dtc)) {
        gUart.sendDtc(dtc);
    }

    ObdAckMsg ack{};
    if (gElm.consumeAckEvent(ack)) {
        gUart.sendAck(ack);
    }

    ObdStatusMsg st{};
    st.v = 1;
    copyStr(st.bt, sizeof(st.bt), gBt.btStateStr());
    copyStr(st.elm, sizeof(st.elm), gElm.stateName());
    copyStr(st.proto, sizeof(st.proto), gElm.protocolName());
    copyStr(st.mac, sizeof(st.mac), gBt.connectedMac());
    st.cfgApplied = gCfgApplied;
    copyStr(st.err, sizeof(st.err), gElm.lastError());
    gUart.update(nowMs, st);

    updateStatusLed(nowMs, gElm.state(), gBt.isConnected(), gElm.hasActiveDtcs());
    delay(2);
}

#endif
