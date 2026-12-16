#include "Elm327Client.h"

#include <cstdio>
#include <cstring>

#include "DtcDecoder.h"
#include "Elm327Parser.h"
#include "PidCatalog.h"

namespace {

constexpr const char* kInitCmds[] = {"ATZ", "ATE0", "ATL0", "ATS0", "ATH0", "ATSP0"};
constexpr size_t kInitCmdCount = sizeof(kInitCmds) / sizeof(kInitCmds[0]);
constexpr uint8_t kCompanionPids[4] = {0x0C, 0x0D, 0x05, 0x10};
constexpr uint32_t kFuelPollIntervalMs = 15000u;

constexpr uint32_t kTimeoutAtzMs = 2500u;
constexpr uint32_t kTimeoutSearchMs = 8000u;
constexpr uint32_t kTimeoutPidMs = 1500u;
constexpr uint32_t kTimeoutDtcMs = 3000u;
constexpr uint32_t kSettleMode04Ms = 400u;
constexpr uint32_t kDtcPollIntervalMs = 10000u;

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dstSize == 0) return;
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    std::strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

uint32_t readU32BE(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

}  // namespace

void Elm327Client::begin(IElmTransport& transport) {
    transport_ = &transport;
    state_ = ElmState::Idle;
    phase_ = Phase::WaitConnect;
    rxLen_ = 0;
    awaitingPrompt_ = false;
    consecutiveErrors_ = 0;
}

const char* Elm327Client::stateName() const {
    switch (state_) {
        case ElmState::Idle: return "idle";
        case ElmState::Init: return "init";
        case ElmState::Ready: return "ready";
        case ElmState::Error: return "err";
        default: return "idle";
    }
}

void Elm327Client::setWantedPid(uint8_t pid) {
    if (PidCatalog::findById(pid) != nullptr) {
        wantedPid_ = pid;
    }
}

void Elm327Client::setTankCapacityL(float liters) {
    fuelCalc_.setTankCapacityL(liters);
}

void Elm327Client::resetTrip() {
    fuelCalc_.resetTrip();
}

void Elm327Client::requestClearDtc() {
    if (transport_ == nullptr || !transport_->isConnected() || state_ != ElmState::Ready) {
        ackEvent_ = ObdAckMsg{};
        copyStr(ackEvent_.op, sizeof(ackEvent_.op), "clear_dtc");
        ackEvent_.ok = false;
        copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "OBD Not Connected");
        ackEventReady_ = true;
        return;
    }
    pendingClearDtc_ = true;
}

void Elm327Client::requestScanDtc() {
    if (transport_ == nullptr || !transport_->isConnected() || state_ != ElmState::Ready) {
        ackEvent_ = ObdAckMsg{};
        copyStr(ackEvent_.op, sizeof(ackEvent_.op), "scan_dtc");
        ackEvent_.ok = false;
        copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "OBD Not Connected");
        ackEventReady_ = true;
        return;
    }
    pendingScanDtc_ = true;
}

bool Elm327Client::consumePidEvent(ObdPidMsg& outMsg) {
    if (!pidEventReady_) return false;
    outMsg = pidEvent_;
    pidEventReady_ = false;
    return true;
}

bool Elm327Client::consumeDtcEvent(ObdDtcMsg& outMsg) {
    if (!dtcEventReady_) return false;
    outMsg = dtcEvent_;
    dtcEventReady_ = false;
    return true;
}

bool Elm327Client::consumeAckEvent(ObdAckMsg& outMsg) {
    if (!ackEventReady_) return false;
    outMsg = ackEvent_;
    ackEventReady_ = false;
    return true;
}

void Elm327Client::setError(const char* err) {
    copyStr(lastError_, sizeof(lastError_), err);
}

void Elm327Client::formatSupportedMask() {
    std::snprintf(supHex_, sizeof(supHex_), "%08lX%08lX%08lX",
                  static_cast<unsigned long>(sup0100_),
                  static_cast<unsigned long>(sup0120_),
                  static_cast<unsigned long>(sup0140_));
}

void Elm327Client::startInit(uint32_t nowMs) {
    state_ = ElmState::Init;
    initStep_ = 0;
    consecutiveErrors_ = 0;
    sup0100_ = 0;
    sup0120_ = 0;
    sup0140_ = 0;
    formatSupportedMask();
    protocol_[0] = '\0';
    lastError_[0] = '\0';
    rxLen_ = 0;
    fuelCalc_.resetSession();
    activeDerivedInputPid_ = 0;
    derivedStep_ = 0;
    mafAttempted_ = false;
    speedAttempted_ = false;
    fuelAttempted_ = false;
    lastFuelPollMs_ = 0;
    sendCommand(kInitCmds[0], Phase::InitCmd, kTimeoutAtzMs, nowMs);
}

void Elm327Client::sendCommand(const char* cmd, Phase nextPhase, uint32_t timeoutMs, uint32_t nowMs) {
    phase_ = nextPhase;
    cmdSentMs_ = nowMs;
    cmdTimeoutMs_ = timeoutMs;
    rxLen_ = 0;
    rxBuf_[0] = '\0';
    awaitingPrompt_ = true;
    if (transport_ != nullptr) {
        transport_->writeLine(cmd);
    }
}

void Elm327Client::update(uint32_t nowMs) {
    if (transport_ == nullptr || !transport_->isConnected()) {
        state_ = ElmState::Idle;
        phase_ = Phase::WaitConnect;
        awaitingPrompt_ = false;
        rxLen_ = 0;
        return;
    }

    if (phase_ == Phase::WaitConnect) {
        startInit(nowMs);
        return;
    }

    if (phase_ == Phase::SettleMode04) {
        if ((nowMs - settleStartMs_) >= kSettleMode04Ms) {
            confirmedCount_ = 0;
            pendingCount_ = 0;
            dtcMil_ = false;
            sendCommand("0101", Phase::PollMil0101, kTimeoutDtcMs, nowMs);
        }
        return;
    }

    while (awaitingPrompt_) {
        const int b = transport_->readByte();
        if (b < 0) {
            break;
        }
        if (b == '>') {
            rxBuf_[rxLen_] = '\0';
            awaitingPrompt_ = false;
            handleResponse(rxBuf_, nowMs);
            break;
        }
        if (rxLen_ + 1 < sizeof(rxBuf_)) {
            rxBuf_[rxLen_++] = static_cast<char>(b);
        }
    }

    if (awaitingPrompt_ && (nowMs - cmdSentMs_) >= cmdTimeoutMs_) {
        awaitingPrompt_ = false;
        handleTimeout(nowMs);
        return;
    }

    if (!awaitingPrompt_ && state_ == ElmState::Ready && phase_ == Phase::ReadyIdle) {
        advanceAfterInitOrReady(nowMs);
    }
}

void Elm327Client::handleTimeout(uint32_t nowMs) {
    ++consecutiveErrors_;
    setError("ELM Timeout");
    if (state_ != ElmState::Ready) {
        if (consecutiveErrors_ >= 3) {
            state_ = ElmState::Error;
            startInit(nowMs);
            return;
        }
        if (phase_ == Phase::InitCmd) {
            const uint32_t to = (initStep_ == 0) ? kTimeoutAtzMs : ((initStep_ == kInitCmdCount - 1) ? kTimeoutSearchMs : kTimeoutPidMs);
            sendCommand(kInitCmds[initStep_], Phase::InitCmd, to, nowMs);
        } else if (phase_ == Phase::Probe0120) {
            sendCommand("0120", Phase::Probe0120, kTimeoutPidMs, nowMs);
        } else if (phase_ == Phase::Probe0140) {
            sendCommand("0140", Phase::Probe0140, kTimeoutPidMs, nowMs);
        } else if (phase_ == Phase::ProbeProto) {
            sendCommand("ATDP", Phase::ProbeProto, kTimeoutPidMs, nowMs);
        } else {
            sendCommand("0100", Phase::Probe0100, kTimeoutSearchMs, nowMs);
        }
        return;
    }

    if (phase_ == Phase::SendMode04) {
        clearInProgress_ = false;
        ackEvent_ = ObdAckMsg{};
        copyStr(ackEvent_.op, sizeof(ackEvent_.op), "clear_dtc");
        ackEvent_.ok = false;
        copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "Clear Timeout");
        ackEventReady_ = true;
    }

    if (consecutiveErrors_ >= 3) {
        startInit(nowMs);
        return;
    }
    phase_ = Phase::ReadyIdle;
    advanceAfterInitOrReady(nowMs);
}

void Elm327Client::finalizeDtcCycle() {
    dtcEvent_ = ObdDtcMsg{};
    dtcEvent_.seq = ++dtcSeq_;
    dtcEvent_.count = static_cast<uint8_t>(DtcDecoder::mergeConfirmedAndPending(
        confirmedBuf_, confirmedCount_, pendingBuf_, pendingCount_,
        dtcEvent_.entries, ObdDtcMsg::kMaxDtcs, dtcEvent_.tot));
    dtcEvent_.mil = dtcMil_ || (confirmedCount_ > 0);
    lastDtcCount_ = dtcEvent_.count;
    dtcEventReady_ = true;

    if (clearInProgress_) {
        clearInProgress_ = false;
        ackEvent_ = ObdAckMsg{};
        copyStr(ackEvent_.op, sizeof(ackEvent_.op), "clear_dtc");
        ackEvent_.ok = true;
        copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "DTCs Cleared");
        ackEventReady_ = true;
    } else if (pendingScanDtc_) {
        pendingScanDtc_ = false;
        ackEvent_ = ObdAckMsg{};
        copyStr(ackEvent_.op, sizeof(ackEvent_.op), "scan_dtc");
        ackEvent_.ok = true;
        copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "DTC Scan Complete");
        ackEventReady_ = true;
    }
}

void Elm327Client::advanceAfterInitOrReady(uint32_t nowMs) {
    if (pendingClearDtc_) {
        pendingClearDtc_ = false;
        clearInProgress_ = true;
        sendCommand("04", Phase::SendMode04, kTimeoutDtcMs, nowMs);
        return;
    }
    if (pendingScanDtc_ || (lastDtcScanMs_ == 0) || (nowMs - lastDtcScanMs_) >= kDtcPollIntervalMs) {
        lastDtcScanMs_ = nowMs;
        confirmedCount_ = 0;
        pendingCount_ = 0;
        dtcMil_ = false;
        sendCommand("0101", Phase::PollMil0101, kTimeoutDtcMs, nowMs);
        return;
    }

    if (PidCatalog::isDerivedPid(wantedPid_)) {
        uint8_t inPid = 0x10;
        if (wantedPid_ == 0xF3) {
            inPid = 0x10;
        } else if (wantedPid_ == 0xF2 &&
                   (!fuelAttempted_ || static_cast<uint32_t>(nowMs - lastFuelPollMs_) >= kFuelPollIntervalMs)) {
            inPid = 0x2F;
            lastFuelPollMs_ = nowMs;
        } else {
            inPid = ((derivedStep_++ & 1u) == 0u) ? 0x10 : 0x0D;
        }
        activeDerivedInputPid_ = inPid;
        char cmd[8];
        std::snprintf(cmd, sizeof(cmd), "01%02X", inPid);
        sendCommand(cmd, Phase::PollDerivedInput, kTimeoutPidMs, nowMs);
        return;
    }

    // 1:4 companion poll cadence around wantedPid_
    ++pollCycleCount_;
    if ((pollCycleCount_ % 4u) == 0u) {
        for (int tries = 0; tries < 4; ++tries) {
            const uint8_t cPid = kCompanionPids[companionIdx_ % 4u];
            companionIdx_ = static_cast<uint8_t>((companionIdx_ + 1u) % 4u);
            if (cPid == wantedPid_) {
                continue;
            }
            if (cPid == 0x10 && sup0100_ != 0u && !PidCatalog::isSupportedInMask(supHex_, 0x10)) {
                continue;
            }
            char cmd[8];
            std::snprintf(cmd, sizeof(cmd), "01%02X", cPid);
            sendCommand(cmd, Phase::PollCompanion, kTimeoutPidMs, nowMs);
            return;
        }
    }

    if (wantedPid_ == 0xFE) {
        sendCommand("ATRV", Phase::PollWantedPid, kTimeoutPidMs, nowMs);
    } else {
        char cmd[8];
        std::snprintf(cmd, sizeof(cmd), "01%02X", wantedPid_);
        sendCommand(cmd, Phase::PollWantedPid, kTimeoutPidMs, nowMs);
    }
}

void Elm327Client::handleResponse(const char* raw, uint32_t nowMs) {
    uint8_t bytes[64]{};
    size_t len = 0;
    bool isCan = false;

    if (phase_ == Phase::InitCmd) {
        const ElmParseStatus st = Elm327Parser::sanitizeAndExtractBytes(raw, bytes, sizeof(bytes), len, isCan);
        if (st == ElmParseStatus::BusError) {
            ++consecutiveErrors_;
            if (consecutiveErrors_ >= 3) startInit(nowMs);
            else sendCommand(kInitCmds[initStep_], Phase::InitCmd, kTimeoutPidMs, nowMs);
            return;
        }
        // '?' on optional ATL0/ATS0/ATH0 is non-fatal on cheap v2.1 clones
        consecutiveErrors_ = 0;
        ++initStep_;
        if (initStep_ < kInitCmdCount) {
            const uint32_t to = (initStep_ == kInitCmdCount - 1) ? kTimeoutSearchMs : kTimeoutPidMs;
            sendCommand(kInitCmds[initStep_], Phase::InitCmd, to, nowMs);
        } else {
            sendCommand("0100", Phase::Probe0100, kTimeoutSearchMs, nowMs);
        }
        return;
    }

    if (phase_ == Phase::ProbeProto) {
        // Extract first non-empty line for protocol name
        const char* p = raw;
        while (*p == '\r' || *p == '\n' || *p == ' ') ++p;
        size_t i = 0;
        while (p[i] != '\0' && p[i] != '\r' && p[i] != '\n' && i + 1 < sizeof(protocol_)) {
            protocol_[i] = p[i];
            ++i;
        }
        protocol_[i] = '\0';
        state_ = ElmState::Ready;
        phase_ = Phase::ReadyIdle;
        lastDtcScanMs_ = 0;
        advanceAfterInitOrReady(nowMs);
        return;
    }

    if (phase_ == Phase::PollWantedPid && wantedPid_ == 0xFE) {
        float volts = 0.0f;
        const bool ok = Elm327Parser::parseAtrv(raw, volts);
        pidEvent_ = ObdPidMsg{};
        pidEvent_.id = 0xFE;
        pidEvent_.val = volts;
        pidEvent_.ok = ok;
        pidEvent_.hasRpm = hasRpm_;
        pidEvent_.rpm = lastRpm_;
        pidEvent_.hasSpd = hasSpd_;
        pidEvent_.spd = lastSpd_;
        pidEvent_.hasClt = hasClt_;
        pidEvent_.clt = lastClt_;
        copyStr(pidEvent_.sup, sizeof(pidEvent_.sup), supHex_);
        pidEventReady_ = true;
        consecutiveErrors_ = 0;
        phase_ = Phase::ReadyIdle;
        return;
    }

    const ElmParseStatus st = Elm327Parser::sanitizeAndExtractBytes(raw, bytes, sizeof(bytes), len, isCan);
    if (st == ElmParseStatus::BusError) {
        ++consecutiveErrors_;
        setError("CAN/Bus Error");
        if (clearInProgress_) {
            clearInProgress_ = false;
            ackEvent_ = ObdAckMsg{};
            copyStr(ackEvent_.op, sizeof(ackEvent_.op), "clear_dtc");
            ackEvent_.ok = false;
            copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "Clear Failed");
            ackEventReady_ = true;
        }
        if (consecutiveErrors_ >= 3) {
            startInit(nowMs);
            return;
        }
        if (state_ != ElmState::Ready) {
            if (phase_ == Phase::Probe0120) sendCommand("0120", Phase::Probe0120, kTimeoutPidMs, nowMs);
            else if (phase_ == Phase::Probe0140) sendCommand("0140", Phase::Probe0140, kTimeoutPidMs, nowMs);
            else if (phase_ == Phase::ProbeProto) sendCommand("ATDP", Phase::ProbeProto, kTimeoutPidMs, nowMs);
            else sendCommand("0100", Phase::Probe0100, kTimeoutSearchMs, nowMs);
            return;
        }
        phase_ = Phase::ReadyIdle;
        return;
    }

    consecutiveErrors_ = 0;

    switch (phase_) {
        case Phase::Probe0100:
            if (st == ElmParseStatus::Ok && len >= 6 && bytes[0] == 0x41 && bytes[1] == 0x00) {
                sup0100_ = readU32BE(&bytes[2]);
                formatSupportedMask();
                if ((sup0100_ & 0x00000001u) != 0u) {
                    sendCommand("0120", Phase::Probe0120, kTimeoutPidMs, nowMs);
                    return;
                }
            }
            sendCommand("ATDP", Phase::ProbeProto, kTimeoutPidMs, nowMs);
            return;

        case Phase::Probe0120:
            if (st == ElmParseStatus::Ok && len >= 6 && bytes[0] == 0x41 && bytes[1] == 0x20) {
                sup0120_ = readU32BE(&bytes[2]);
                formatSupportedMask();
                if ((sup0120_ & 0x00000001u) != 0u) {
                    sendCommand("0140", Phase::Probe0140, kTimeoutPidMs, nowMs);
                    return;
                }
            }
            sendCommand("ATDP", Phase::ProbeProto, kTimeoutPidMs, nowMs);
            return;

        case Phase::Probe0140:
            if (st == ElmParseStatus::Ok && len >= 6 && bytes[0] == 0x41 && bytes[1] == 0x40) {
                sup0140_ = readU32BE(&bytes[2]);
                formatSupportedMask();
            }
            sendCommand("ATDP", Phase::ProbeProto, kTimeoutPidMs, nowMs);
            return;

        case Phase::PollMil0101:
            if (st == ElmParseStatus::Ok) {
                Elm327Parser::parseMilStatus(bytes, len, dtcMil_);
            }
            sendCommand("03", Phase::PollMode03, kTimeoutDtcMs, nowMs);
            return;

        case Phase::PollMode03:
            if (st == ElmParseStatus::Ok && len >= 3 && bytes[0] == 0x43) {
                const bool canCount = isCan || ((len >= 4) && ((len - 2) % 2 == 0) && (bytes[1] <= 3));
                confirmedCount_ = DtcDecoder::parseModeBytes(0x43, bytes, len, canCount, confirmedBuf_, 16);
            } else if (st == ElmParseStatus::NoData || (st == ElmParseStatus::Ok && len == 2 && bytes[0] == 0x43)) {
                confirmedCount_ = 0;
            }
            sendCommand("07", Phase::PollMode07, kTimeoutDtcMs, nowMs);
            return;

        case Phase::PollMode07:
            if (st == ElmParseStatus::Ok && len >= 3 && bytes[0] == 0x47) {
                const bool canCount = isCan || ((len >= 4) && ((len - 2) % 2 == 0) && (bytes[1] <= 3));
                pendingCount_ = DtcDecoder::parseModeBytes(0x47, bytes, len, canCount, pendingBuf_, 16);
            } else if (st == ElmParseStatus::NoData || (st == ElmParseStatus::Ok && len == 2 && bytes[0] == 0x47)) {
                pendingCount_ = 0;
            }
            finalizeDtcCycle();
            phase_ = Phase::ReadyIdle;
            return;

        case Phase::SendMode04:
            if (st == ElmParseStatus::Ok || std::strstr(raw, "OK") != nullptr || std::strstr(raw, "44") != nullptr) {
                settleStartMs_ = nowMs;
                phase_ = Phase::SettleMode04;
            } else {
                clearInProgress_ = false;
                ackEvent_ = ObdAckMsg{};
                copyStr(ackEvent_.op, sizeof(ackEvent_.op), "clear_dtc");
                ackEvent_.ok = false;
                copyStr(ackEvent_.msg, sizeof(ackEvent_.msg), "Clear Rejected");
                ackEventReady_ = true;
                phase_ = Phase::ReadyIdle;
            }
            return;

        case Phase::PollWantedPid: {
            float val = 0.0f;
            const bool ok = (st == ElmParseStatus::Ok && len >= 3 && bytes[0] == 0x41 && bytes[1] == wantedPid_ &&
                             PidCatalog::decodeMode01(wantedPid_, &bytes[2], len - 2, val));
            if (ok) {
                if (wantedPid_ == 0x0C) { hasRpm_ = true; lastRpm_ = val; }
                if (wantedPid_ == 0x0D) { hasSpd_ = true; lastSpd_ = val; fuelCalc_.onSpeed(val, nowMs); speedAttempted_ = true; }
                if (wantedPid_ == 0x05) { hasClt_ = true; lastClt_ = val; }
                if (wantedPid_ == 0x10) { fuelCalc_.onMaf(val, nowMs); mafAttempted_ = true; }
                if (wantedPid_ == 0x2F) { fuelCalc_.onFuelLevel(val, nowMs); fuelAttempted_ = true; lastFuelPollMs_ = nowMs; }
            }
            pidEvent_ = ObdPidMsg{};
            pidEvent_.id = wantedPid_;
            pidEvent_.val = val;
            pidEvent_.ok = ok;
            pidEvent_.hasRpm = hasRpm_;
            pidEvent_.rpm = lastRpm_;
            pidEvent_.hasSpd = hasSpd_;
            pidEvent_.spd = lastSpd_;
            pidEvent_.hasClt = hasClt_;
            pidEvent_.clt = lastClt_;
            copyStr(pidEvent_.sup, sizeof(pidEvent_.sup), supHex_);
            pidEventReady_ = true;
            phase_ = Phase::ReadyIdle;
            return;
        }

        case Phase::PollDerivedInput: {
            float val = 0.0f;
            const uint8_t inPid = activeDerivedInputPid_;
            const bool ok = (st == ElmParseStatus::Ok && len >= 3 && bytes[0] == 0x41 && bytes[1] == inPid &&
                             PidCatalog::decodeMode01(inPid, &bytes[2], len - 2, val));
            if (inPid == 0x10) mafAttempted_ = true;
            else if (inPid == 0x0D) speedAttempted_ = true;
            else if (inPid == 0x2F) fuelAttempted_ = true;

            if (ok) {
                if (inPid == 0x10) {
                    fuelCalc_.onMaf(val, nowMs);
                } else if (inPid == 0x0D) {
                    hasSpd_ = true;
                    lastSpd_ = val;
                    fuelCalc_.onSpeed(val, nowMs);
                } else if (inPid == 0x2F) {
                    fuelCalc_.onFuelLevel(val, nowMs);
                }
            } else if (st == ElmParseStatus::NoData) {
                if (inPid == 0x10) fuelCalc_.markMafUnavailable();
                else if (inPid == 0x2F) fuelCalc_.markFuelLevelUnavailable();
            }

            float derivedVal = 0.0f;
            const bool derivedOk = fuelCalc_.compute(wantedPid_, derivedVal);
            bool allInputsAttempted = false;
            if (wantedPid_ == 0xF3) {
                allInputsAttempted = mafAttempted_;
            } else if (wantedPid_ == 0xF0 || wantedPid_ == 0xF1) {
                allInputsAttempted = mafAttempted_ && speedAttempted_;
            } else if (wantedPid_ == 0xF2) {
                allInputsAttempted = mafAttempted_ && speedAttempted_ && fuelAttempted_;
            }

            if (derivedOk || allInputsAttempted) {
                pidEvent_ = ObdPidMsg{};
                pidEvent_.id = wantedPid_;
                pidEvent_.val = derivedVal;
                pidEvent_.ok = derivedOk;
                pidEvent_.hasRpm = hasRpm_;
                pidEvent_.rpm = lastRpm_;
                pidEvent_.hasSpd = hasSpd_;
                pidEvent_.spd = lastSpd_;
                pidEvent_.hasClt = hasClt_;
                pidEvent_.clt = lastClt_;
                copyStr(pidEvent_.sup, sizeof(pidEvent_.sup), supHex_);
                pidEventReady_ = true;
            }
            phase_ = Phase::ReadyIdle;
            return;
        }

        case Phase::PollCompanion:
            if (st == ElmParseStatus::Ok && len >= 3 && bytes[0] == 0x41) {
                float val = 0.0f;
                const uint8_t rPid = bytes[1];
                if (PidCatalog::decodeMode01(rPid, &bytes[2], len - 2, val)) {
                    if (rPid == 0x0C) { hasRpm_ = true; lastRpm_ = val; }
                    if (rPid == 0x0D) { hasSpd_ = true; lastSpd_ = val; fuelCalc_.onSpeed(val, nowMs); speedAttempted_ = true; }
                    if (rPid == 0x05) { hasClt_ = true; lastClt_ = val; }
                    if (rPid == 0x10) { fuelCalc_.onMaf(val, nowMs); mafAttempted_ = true; }
                }
            }
            phase_ = Phase::ReadyIdle;
            return;

        default:
            phase_ = Phase::ReadyIdle;
            return;
    }
}
