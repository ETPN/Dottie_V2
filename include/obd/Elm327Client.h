#pragma once

#include <cstddef>
#include <cstdint>

#include "FuelEconomyCalc.h"
#include "ObdTypes.h"

class IElmTransport {
public:
    virtual ~IElmTransport() = default;
    virtual bool isConnected() const = 0;
    virtual bool writeLine(const char* cmd) = 0;
    virtual int readByte() = 0;
};

enum class ElmState : uint8_t {
    Idle = 0,
    Init,
    Ready,
    Error
};

class Elm327Client {
public:
    void begin(IElmTransport& transport);
    void update(uint32_t nowMs);

    void setWantedPid(uint8_t pid);
    void setTankCapacityL(float liters);
    void resetTrip();
    void requestClearDtc();
    void requestScanDtc();

    ElmState state() const { return state_; }
    const char* stateName() const;
    const char* protocolName() const { return protocol_; }
    const char* lastError() const { return lastError_; }
    bool hasActiveDtcs() const { return lastDtcCount_ > 0; }

    bool consumePidEvent(ObdPidMsg& outMsg);
    bool consumeDtcEvent(ObdDtcMsg& outMsg);
    bool consumeAckEvent(ObdAckMsg& outMsg);

private:
    enum class Phase : uint8_t {
        WaitConnect = 0,
        InitCmd,
        Probe0100,
        Probe0120,
        Probe0140,
        ProbeProto,
        ReadyIdle,
        PollWantedPid,
        PollDerivedInput,
        PollCompanion,
        PollMil0101,
        PollMode03,
        PollMode07,
        SendMode04,
        SettleMode04
    };

    void startInit(uint32_t nowMs);
    void sendCommand(const char* cmd, Phase nextPhase, uint32_t timeoutMs, uint32_t nowMs);
    void handleResponse(const char* raw, uint32_t nowMs);
    void handleTimeout(uint32_t nowMs);
    void advanceAfterInitOrReady(uint32_t nowMs);
    void finalizeDtcCycle();
    void setError(const char* err);
    void formatSupportedMask();

    IElmTransport* transport_ = nullptr;
    ElmState state_ = ElmState::Idle;
    Phase phase_ = Phase::WaitConnect;

    uint8_t initStep_ = 0;
    uint32_t cmdSentMs_ = 0;
    uint32_t cmdTimeoutMs_ = 1500;
    uint32_t settleStartMs_ = 0;
    uint32_t lastDtcScanMs_ = 0;
    bool awaitingPrompt_ = false;

    char rxBuf_[512]{};
    size_t rxLen_ = 0;

    uint8_t wantedPid_ = 0x0C;
    uint8_t pollCycleCount_ = 0;
    uint8_t companionIdx_ = 0;
    uint8_t consecutiveErrors_ = 0;

    bool pendingClearDtc_ = false;
    bool pendingScanDtc_ = false;
    bool clearInProgress_ = false;

    uint32_t sup0100_ = 0;
    uint32_t sup0120_ = 0;
    uint32_t sup0140_ = 0;
    char supHex_[25] = "000000000000000000000000";

    char protocol_[20] = "";
    char lastError_[48] = "";

    bool hasRpm_ = false;
    float lastRpm_ = 0.0f;
    bool hasSpd_ = false;
    float lastSpd_ = 0.0f;
    bool hasClt_ = false;
    float lastClt_ = 0.0f;

    bool dtcMil_ = false;
    uint16_t confirmedBuf_[16]{};
    size_t confirmedCount_ = 0;
    uint16_t pendingBuf_[16]{};
    size_t pendingCount_ = 0;
    uint32_t dtcSeq_ = 0;
    uint8_t lastDtcCount_ = 0;

    bool pidEventReady_ = false;
    ObdPidMsg pidEvent_{};
    bool dtcEventReady_ = false;
    ObdDtcMsg dtcEvent_{};
    bool ackEventReady_ = false;
    ObdAckMsg ackEvent_{};

    FuelEconomyCalc fuelCalc_{};
    uint8_t activeDerivedInputPid_ = 0;
    uint8_t derivedStep_ = 0;
    bool mafAttempted_ = false;
    bool speedAttempted_ = false;
    bool fuelAttempted_ = false;
    uint32_t lastFuelPollMs_ = 0;
};
