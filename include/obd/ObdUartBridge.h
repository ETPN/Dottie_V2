#pragma once

#include <cstddef>
#include <cstdint>

#include "ObdTypes.h"
#include "ProtoFrame.h"

class ObdUartBridge {
public:
    void begin(uint8_t rxPin, uint8_t txPin);
    void update(uint32_t nowMs, const ObdStatusMsg& status);

    bool consumeCfg(ObdCfgMsg& outCfg);
    bool consumeCmd(ObdCmdMsg& outCmd);

    void sendPid(const ObdPidMsg& msg);
    void sendDtc(const ObdDtcMsg& msg);
    void sendAck(const ObdAckMsg& msg);
    void sendStatusNow(const ObdStatusMsg& status, uint32_t nowMs);

private:
    void processRxLine(const char* line, size_t len);

    char rxLine_[ProtoFrame::kMaxFrameLen + 8]{};
    size_t rxLen_ = 0;

    uint32_t lastStatusTxMs_ = 0;
    char lastBt_[8] = "";
    char lastElm_[8] = "";
    bool lastCfg_ = false;

    bool cfgReady_ = false;
    ObdCfgMsg cfgMsg_{};
    bool cmdReady_ = false;
    ObdCmdMsg cmdMsg_{};
};
