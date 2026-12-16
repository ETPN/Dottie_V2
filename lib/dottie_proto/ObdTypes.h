#pragma once

#include <cstddef>
#include <cstdint>

struct ObdDtcEntry {
    char code[6];
    char status;  // 'C' = Confirmed, 'P' = Pending
    char desc[81];
};

struct ObdStatusMsg {
    uint8_t v = 1;
    char bt[8] = "off";
    char elm[8] = "idle";
    char proto[20] = "";
    char mac[18] = "";
    bool cfgApplied = false;
    char err[48] = "";
};

struct ObdPidMsg {
    uint8_t id = 0x0C;
    float val = 0.0f;
    bool ok = false;
    bool hasRpm = false;
    float rpm = 0.0f;
    bool hasSpd = false;
    float spd = 0.0f;
    bool hasClt = false;
    float clt = 0.0f;
    char sup[25] = "";
};

struct ObdDtcMsg {
    static constexpr size_t kMaxDtcs = 12;
    static constexpr size_t kMaxDescLen = 80;

    uint32_t seq = 0;
    bool mil = false;
    uint16_t tot = 0;
    uint8_t count = 0;
    ObdDtcEntry entries[kMaxDtcs]{};
};

struct ObdAckMsg {
    char op[20] = "";
    bool ok = false;
    char msg[48] = "";
};

struct ObdCfgMsg {
    uint8_t pid = 0x0C;
    char btName[33] = "OBDII";
    char btMac[18] = "";
    char btPin[9] = "1234";
    float tankL = 50.0f;
};

struct ObdCmdMsg {
    char op[20] = "";
};

enum class ProtoMsgType : uint8_t {
    None = 0,
    Status,
    Pid,
    Dtc,
    Ack,
    Cfg,
    Cmd
};

struct ProtoMessage {
    ProtoMsgType type = ProtoMsgType::None;
    ObdStatusMsg status{};
    ObdPidMsg pid{};
    ObdDtcMsg dtc{};
    ObdAckMsg ack{};
    ObdCfgMsg cfg{};
    ObdCmdMsg cmd{};
};

struct ObdSnapshot {
    bool linkAlive = false;
    char btState[8] = "off";
    char elmState[8] = "idle";
    char proto[20] = "";
    char mac[18] = "";
    char lastError[48] = "";
    bool cfgApplied = false;

    uint8_t wantedPid = 0x0C;
    float wantedValSi = 0.0f;
    bool wantedValid = false;
    bool hasRpm = false;
    float rpm = 0.0f;
    bool hasSpd = false;
    float speedKmh = 0.0f;
    bool hasClt = false;
    float coolantC = 0.0f;
    char supportedMask[25] = "";

    uint32_t dtcSeq = 0;
    bool milOn = false;
    uint16_t dtcTotal = 0;
    uint8_t dtcCount = 0;
    ObdDtcEntry dtcs[ObdDtcMsg::kMaxDtcs]{};

    bool simActive = false;
};
