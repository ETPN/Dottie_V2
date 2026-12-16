#include "ObdLink.h"

#include <cstring>

namespace {

constexpr uint32_t kLinkTimeoutMs = 3500u;
constexpr uint32_t kCfgResyncCooldownMs = 1500u;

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

void ObdLink::pushTx(const char* frame) {
    if (frame == nullptr || frame[0] == '\0' || txCount_ >= kTxQueueCap) {
        return;
    }
    copyStr(txQueue_[txTail_], sizeof(txQueue_[txTail_]), frame);
    txTail_ = (txTail_ + 1u) % kTxQueueCap;
    ++txCount_;
}

bool ObdLink::takePendingTx(char* outBuf, size_t outCap) {
    if (txCount_ == 0 || outBuf == nullptr || outCap == 0) {
        return false;
    }
    copyStr(outBuf, outCap, txQueue_[txHead_]);
    txHead_ = (txHead_ + 1u) % kTxQueueCap;
    --txCount_;
    return true;
}

void ObdLink::queueCommand(const char* op) {
    ObdCmdMsg cmd{};
    copyStr(cmd.op, sizeof(cmd.op), op);
    char frame[ProtoFrame::kMaxFrameLen]{};
    if (ProtoFrame::encodeCmd(cmd, frame, sizeof(frame))) {
        pushTx(frame);
    }
}

void ObdLink::queueConfig(const DottieConfig& cfg) {
    if (cfg.wantedPid != snap_.wantedPid) {
        snap_.wantedValid = false;
    }
    ObdCfgMsg msg{};
    msg.pid = cfg.wantedPid;
    msg.tankL = cfg.tankCapacityL;
    copyStr(msg.btName, sizeof(msg.btName), cfg.btName);
    copyStr(msg.btMac, sizeof(msg.btMac), cfg.btMac);
    copyStr(msg.btPin, sizeof(msg.btPin), cfg.btPin);
    char frame[ProtoFrame::kMaxFrameLen]{};
    if (ProtoFrame::encodeCfg(msg, frame, sizeof(frame))) {
        pushTx(frame);
    }
}

void ObdLink::feedBytes(const uint8_t* data, size_t len, uint32_t nowMs) {
    if (data == nullptr) return;
    for (size_t i = 0; i < len; ++i) {
        const char c = static_cast<char>(data[i]);
        if (c == '\n') {
            rxLine_[rxLen_] = '\0';
            if (rxLen_ > 0) {
                processLine(rxLine_, rxLen_, nowMs);
            }
            rxLen_ = 0;
        } else if (rxLen_ + 1 < sizeof(rxLine_)) {
            rxLine_[rxLen_++] = c;
        } else {
            ++rxErrors_;
            rxLen_ = 0;
        }
    }
}

void ObdLink::processLine(const char* line, size_t len, uint32_t nowMs) {
    ProtoMessage msg{};
    if (!ProtoFrame::decodeLine(line, len, msg)) {
        ++rxErrors_;
        return;
    }

    lastRxMs_ = nowMs;
    snap_.linkAlive = true;

    switch (msg.type) {
        case ProtoMsgType::Status:
            copyStr(snap_.btState, sizeof(snap_.btState), msg.status.bt);
            copyStr(snap_.elmState, sizeof(snap_.elmState), msg.status.elm);
            copyStr(snap_.proto, sizeof(snap_.proto), msg.status.proto);
            copyStr(snap_.mac, sizeof(snap_.mac), msg.status.mac);
            copyStr(snap_.lastError, sizeof(snap_.lastError), msg.status.err);
            snap_.cfgApplied = msg.status.cfgApplied;
            break;

        case ProtoMsgType::Pid:
            snap_.wantedPid = msg.pid.id;
            snap_.wantedValSi = msg.pid.val;
            snap_.wantedValid = msg.pid.ok;
            snap_.hasRpm = msg.pid.hasRpm;
            snap_.rpm = msg.pid.rpm;
            snap_.hasSpd = msg.pid.hasSpd;
            snap_.speedKmh = msg.pid.spd;
            snap_.hasClt = msg.pid.hasClt;
            snap_.coolantC = msg.pid.clt;
            if (msg.pid.sup[0] != '\0') {
                copyStr(snap_.supportedMask, sizeof(snap_.supportedMask), msg.pid.sup);
            }
            break;

        case ProtoMsgType::Dtc: {
            snap_.dtcSeq = msg.dtc.seq;
            snap_.milOn = msg.dtc.mil;
            snap_.dtcTotal = msg.dtc.tot;
            snap_.dtcCount = msg.dtc.count;
            for (uint8_t i = 0; i < msg.dtc.count; ++i) {
                snap_.dtcs[i] = msg.dtc.entries[i];
            }

            if (msg.dtc.count == 0) {
                ackSetCount_ = 0;
            } else {
                bool anyNew = false;
                for (uint8_t i = 0; i < msg.dtc.count; ++i) {
                    bool seen = false;
                    for (uint8_t j = 0; j < ackSetCount_; ++j) {
                        if (std::strcmp(msg.dtc.entries[i].code, ackSet_[j].code) == 0 &&
                            msg.dtc.entries[i].status == ackSet_[j].status) {
                            seen = true;
                            break;
                        }
                    }
                    if (!seen) {
                        anyNew = true;
                        break;
                    }
                }
                if (anyNew) {
                    newDtcAlert_ = true;
                }
                ackSetCount_ = msg.dtc.count;
                for (uint8_t i = 0; i < ackSetCount_; ++i) {
                    ackSet_[i] = msg.dtc.entries[i];
                }
            }
            break;
        }

        case ProtoMsgType::Ack:
            lastAck_ = msg.ack;
            ackReady_ = true;
            break;

        default:
            break;
    }
}

void ObdLink::update(uint32_t nowMs, const DottieConfig& cfg) {
    if (lastRxMs_ == 0 || (nowMs - lastRxMs_) >= kLinkTimeoutMs) {
        snap_.linkAlive = false;
    }

    const bool justCameAlive = snap_.linkAlive && !prevLinkAlive_;
    prevLinkAlive_ = snap_.linkAlive;

    if (snap_.linkAlive && (justCameAlive || !snap_.cfgApplied)) {
        if (lastCfgTxMs_ == 0 || (nowMs - lastCfgTxMs_) >= kCfgResyncCooldownMs) {
            queueConfig(cfg);
            lastCfgTxMs_ = nowMs;
        }
    }
}

bool ObdLink::consumeNewDtcAlert() {
    if (!newDtcAlert_) return false;
    newDtcAlert_ = false;
    return true;
}

bool ObdLink::consumeAck(ObdAckMsg& outAck) {
    if (!ackReady_) return false;
    outAck = lastAck_;
    ackReady_ = false;
    return true;
}
