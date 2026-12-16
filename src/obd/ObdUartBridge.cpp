#ifndef DOTTIE_NATIVE_TEST

#include "ObdUartBridge.h"

#include <Arduino.h>
#include <cstring>

namespace {
constexpr uint32_t kStatusHeartbeatMs = 1000u;
}

void ObdUartBridge::begin(uint8_t rxPin, uint8_t txPin) {
    Serial2.begin(115200, SERIAL_8N1, rxPin, txPin);
    rxLen_ = 0;
    lastStatusTxMs_ = 0;
}

void ObdUartBridge::sendStatusNow(const ObdStatusMsg& status, uint32_t nowMs) {
    char frame[ProtoFrame::kMaxFrameLen]{};
    if (ProtoFrame::encodeStatus(status, frame, sizeof(frame))) {
        Serial2.print(frame);
        lastStatusTxMs_ = nowMs;
        std::strncpy(lastBt_, status.bt, sizeof(lastBt_) - 1);
        std::strncpy(lastElm_, status.elm, sizeof(lastElm_) - 1);
        lastCfg_ = status.cfgApplied;
    }
}

void ObdUartBridge::update(uint32_t nowMs, const ObdStatusMsg& status) {
    while (Serial2.available() > 0) {
        const int c = Serial2.read();
        if (c < 0) break;
        if (c == '\n') {
            rxLine_[rxLen_] = '\0';
            if (rxLen_ > 0) {
                processRxLine(rxLine_, rxLen_);
            }
            rxLen_ = 0;
        } else if (rxLen_ + 1 < sizeof(rxLine_)) {
            rxLine_[rxLen_++] = static_cast<char>(c);
        } else {
            rxLen_ = 0;
        }
    }

    const bool stateChanged = (std::strcmp(lastBt_, status.bt) != 0) ||
                              (std::strcmp(lastElm_, status.elm) != 0) ||
                              (lastCfg_ != status.cfgApplied);
    if (stateChanged || (lastStatusTxMs_ == 0) || (nowMs - lastStatusTxMs_) >= kStatusHeartbeatMs) {
        sendStatusNow(status, nowMs);
    }
}

void ObdUartBridge::processRxLine(const char* line, size_t len) {
    ProtoMessage msg{};
    if (!ProtoFrame::decodeLine(line, len, msg)) {
        return;
    }
    if (msg.type == ProtoMsgType::Cfg) {
        cfgMsg_ = msg.cfg;
        cfgReady_ = true;
    } else if (msg.type == ProtoMsgType::Cmd) {
        cmdMsg_ = msg.cmd;
        cmdReady_ = true;
    }
}

bool ObdUartBridge::consumeCfg(ObdCfgMsg& outCfg) {
    if (!cfgReady_) return false;
    outCfg = cfgMsg_;
    cfgReady_ = false;
    return true;
}

bool ObdUartBridge::consumeCmd(ObdCmdMsg& outCmd) {
    if (!cmdReady_) return false;
    outCmd = cmdMsg_;
    cmdReady_ = false;
    return true;
}

void ObdUartBridge::sendPid(const ObdPidMsg& msg) {
    char frame[ProtoFrame::kMaxFrameLen]{};
    if (ProtoFrame::encodePid(msg, frame, sizeof(frame))) {
        Serial2.print(frame);
    }
}

void ObdUartBridge::sendDtc(const ObdDtcMsg& msg) {
    char frame[ProtoFrame::kMaxFrameLen]{};
    if (ProtoFrame::encodeDtc(msg, frame, sizeof(frame))) {
        Serial2.print(frame);
    }
}

void ObdUartBridge::sendAck(const ObdAckMsg& msg) {
    char frame[ProtoFrame::kMaxFrameLen]{};
    if (ProtoFrame::encodeAck(msg, frame, sizeof(frame))) {
        Serial2.print(frame);
    }
}

#endif
