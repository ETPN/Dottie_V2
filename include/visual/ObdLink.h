#pragma once

#include <cstddef>
#include <cstdint>

#include "ConfigModel.h"
#include "ObdTypes.h"
#include "ProtoFrame.h"

class ObdLink {
public:
    void feedBytes(const uint8_t* data, size_t len, uint32_t nowMs);
    void update(uint32_t nowMs, const DottieConfig& cfg);

    bool takePendingTx(char* outBuf, size_t outCap);
    void queueCommand(const char* op);
    void queueConfig(const DottieConfig& cfg);

    const ObdSnapshot& snapshot() const { return snap_; }
    ObdSnapshot& mutableSnapshot() { return snap_; }

    bool consumeNewDtcAlert();
    bool consumeAck(ObdAckMsg& outAck);
    uint32_t rxErrorCount() const { return rxErrors_; }

private:
    void processLine(const char* line, size_t len, uint32_t nowMs);
    void pushTx(const char* frame);

    static constexpr size_t kTxQueueCap = 4;

    ObdSnapshot snap_{};
    char rxLine_[ProtoFrame::kMaxFrameLen + 8]{};
    size_t rxLen_ = 0;
    uint32_t rxErrors_ = 0;

    uint32_t lastRxMs_ = 0;
    bool prevLinkAlive_ = false;
    uint32_t lastCfgTxMs_ = 0;

    ObdDtcEntry ackSet_[ObdDtcMsg::kMaxDtcs]{};
    uint8_t ackSetCount_ = 0;
    bool newDtcAlert_ = false;

    bool ackReady_ = false;
    ObdAckMsg lastAck_{};

    char txQueue_[kTxQueueCap][ProtoFrame::kMaxFrameLen]{};
    size_t txHead_ = 0;
    size_t txTail_ = 0;
    size_t txCount_ = 0;
};
