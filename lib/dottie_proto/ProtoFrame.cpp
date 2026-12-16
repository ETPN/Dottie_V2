#include "ProtoFrame.h"

#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>

#include "ProtoCrc.h"

namespace ProtoFrame {
namespace {

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dstSize == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    std::strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool serializeDoc(const JsonDocument& doc, char* out, size_t outCap) {
    char jsonBuf[kMaxFrameLen];
    const size_t n = serializeJson(doc, jsonBuf, sizeof(jsonBuf));
    if (n == 0 || n >= sizeof(jsonBuf)) {
        return false;
    }
    return encode(jsonBuf, out, outCap);
}

}  // namespace

bool encode(const char* json, char* out, size_t outCap) {
    if (json == nullptr || out == nullptr) {
        return false;
    }
    const size_t jsonLen = std::strlen(json);
    // <json> + '*' + 4 hex + '\n' + '\0'
    if (jsonLen == 0 || (jsonLen + 6u) > kMaxFrameLen || (jsonLen + 7u) > outCap) {
        return false;
    }
    const uint16_t crc = ProtoCrc::ccittFalse(reinterpret_cast<const uint8_t*>(json), jsonLen);
    std::memcpy(out, json, jsonLen);
    std::snprintf(out + jsonLen, outCap - jsonLen, "*%04X\n", static_cast<unsigned>(crc));
    return true;
}

bool validateAndExtract(const char* line, size_t len, const char*& jsonStart, size_t& jsonLen) {
    jsonStart = nullptr;
    jsonLen = 0;
    if (line == nullptr || len == 0 || len > kMaxFrameLen) {
        return false;
    }
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        --len;
    }
    if (len < 6) {
        return false;
    }
    if (line[len - 5] != '*') {
        return false;
    }
    uint16_t expectedCrc = 0;
    for (int i = 0; i < 4; ++i) {
        const int hv = hexVal(line[len - 4 + i]);
        if (hv < 0) {
            return false;
        }
        expectedCrc = static_cast<uint16_t>((expectedCrc << 4) | static_cast<uint16_t>(hv));
    }
    const size_t payloadLen = len - 5;
    if (payloadLen == 0) {
        return false;
    }
    const uint16_t actualCrc = ProtoCrc::ccittFalse(reinterpret_cast<const uint8_t*>(line), payloadLen);
    if (actualCrc != expectedCrc) {
        return false;
    }
    jsonStart = line;
    jsonLen = payloadLen;
    return true;
}

bool encodeStatus(const ObdStatusMsg& msg, char* out, size_t outCap) {
    JsonDocument doc;
    doc["t"] = "st";
    doc["v"] = msg.v;
    doc["bt"] = msg.bt;
    doc["elm"] = msg.elm;
    doc["proto"] = msg.proto;
    doc["mac"] = msg.mac;
    doc["cfg"] = msg.cfgApplied;
    doc["err"] = msg.err;
    return serializeDoc(doc, out, outCap);
}

bool encodePid(const ObdPidMsg& msg, char* out, size_t outCap) {
    JsonDocument doc;
    doc["t"] = "pid";
    doc["id"] = msg.id;
    doc["val"] = msg.val;
    doc["ok"] = msg.ok;
    if (msg.hasRpm) doc["rpm"] = msg.rpm;
    if (msg.hasSpd) doc["spd"] = msg.spd;
    if (msg.hasClt) doc["clt"] = msg.clt;
    if (msg.sup[0] != '\0') doc["sup"] = msg.sup;
    return serializeDoc(doc, out, outCap);
}

bool encodeDtc(const ObdDtcMsg& msg, char* out, size_t outCap) {
    JsonDocument doc;
    doc["t"] = "dtc";
    doc["seq"] = msg.seq;
    doc["mil"] = msg.mil;
    doc["tot"] = msg.tot;
    JsonArray arr = doc["c"].to<JsonArray>();
    const size_t n = (msg.count < ObdDtcMsg::kMaxDtcs) ? msg.count : ObdDtcMsg::kMaxDtcs;
    for (size_t i = 0; i < n; ++i) {
        JsonArray item = arr.add<JsonArray>();
        item.add(msg.entries[i].code);
        char stStr[2] = {msg.entries[i].status == 'P' ? 'P' : 'C', '\0'};
        item.add(stStr);
        char descClip[ObdDtcMsg::kMaxDescLen + 1];
        copyStr(descClip, sizeof(descClip), msg.entries[i].desc);
        item.add(descClip);
    }
    return serializeDoc(doc, out, outCap);
}

bool encodeAck(const ObdAckMsg& msg, char* out, size_t outCap) {
    JsonDocument doc;
    doc["t"] = "ack";
    doc["op"] = msg.op;
    doc["ok"] = msg.ok;
    doc["msg"] = msg.msg;
    return serializeDoc(doc, out, outCap);
}

bool encodeCfg(const ObdCfgMsg& msg, char* out, size_t outCap) {
    JsonDocument doc;
    doc["t"] = "cfg";
    doc["pid"] = msg.pid;
    doc["btName"] = msg.btName;
    doc["btMac"] = msg.btMac;
    doc["btPin"] = msg.btPin;
    doc["tankL"] = msg.tankL;
    return serializeDoc(doc, out, outCap);
}

bool encodeCmd(const ObdCmdMsg& msg, char* out, size_t outCap) {
    JsonDocument doc;
    doc["t"] = "cmd";
    doc["op"] = msg.op;
    return serializeDoc(doc, out, outCap);
}

bool decodeLine(const char* line, size_t len, ProtoMessage& out) {
    out = ProtoMessage{};
    const char* jsonStart = nullptr;
    size_t jsonLen = 0;
    if (!validateAndExtract(line, len, jsonStart, jsonLen)) {
        return false;
    }

    JsonDocument doc;
    if (deserializeJson(doc, jsonStart, jsonLen) != DeserializationError::Ok) {
        return false;
    }
    const char* t = doc["t"] | "";
    if (std::strcmp(t, "st") == 0) {
        out.type = ProtoMsgType::Status;
        out.status.v = doc["v"] | 1;
        copyStr(out.status.bt, sizeof(out.status.bt), doc["bt"] | "off");
        copyStr(out.status.elm, sizeof(out.status.elm), doc["elm"] | "idle");
        copyStr(out.status.proto, sizeof(out.status.proto), doc["proto"] | "");
        copyStr(out.status.mac, sizeof(out.status.mac), doc["mac"] | "");
        out.status.cfgApplied = doc["cfg"] | false;
        copyStr(out.status.err, sizeof(out.status.err), doc["err"] | "");
        return true;
    }
    if (std::strcmp(t, "pid") == 0) {
        out.type = ProtoMsgType::Pid;
        out.pid.id = doc["id"] | 0x0C;
        out.pid.val = doc["val"] | 0.0f;
        out.pid.ok = doc["ok"] | false;
        if (!doc["rpm"].isNull()) {
            out.pid.hasRpm = true;
            out.pid.rpm = doc["rpm"] | 0.0f;
        }
        if (!doc["spd"].isNull()) {
            out.pid.hasSpd = true;
            out.pid.spd = doc["spd"] | 0.0f;
        }
        if (!doc["clt"].isNull()) {
            out.pid.hasClt = true;
            out.pid.clt = doc["clt"] | 0.0f;
        }
        copyStr(out.pid.sup, sizeof(out.pid.sup), doc["sup"] | "");
        return true;
    }
    if (std::strcmp(t, "dtc") == 0) {
        out.type = ProtoMsgType::Dtc;
        out.dtc.seq = doc["seq"] | 0u;
        out.dtc.mil = doc["mil"] | false;
        out.dtc.tot = doc["tot"] | 0u;
        JsonArrayConst arr = doc["c"].as<JsonArrayConst>();
        uint8_t idx = 0;
        for (JsonArrayConst item : arr) {
            if (idx >= ObdDtcMsg::kMaxDtcs) {
                break;
            }
            const char* code = item[0] | "";
            const char* st = item[1] | "C";
            const char* desc = item[2] | "";
            copyStr(out.dtc.entries[idx].code, sizeof(out.dtc.entries[idx].code), code);
            out.dtc.entries[idx].status = (st[0] == 'P') ? 'P' : 'C';
            copyStr(out.dtc.entries[idx].desc, sizeof(out.dtc.entries[idx].desc), desc);
            ++idx;
        }
        out.dtc.count = idx;
        return true;
    }
    if (std::strcmp(t, "ack") == 0) {
        out.type = ProtoMsgType::Ack;
        copyStr(out.ack.op, sizeof(out.ack.op), doc["op"] | "");
        out.ack.ok = doc["ok"] | false;
        copyStr(out.ack.msg, sizeof(out.ack.msg), doc["msg"] | "");
        return true;
    }
    if (std::strcmp(t, "cfg") == 0) {
        out.type = ProtoMsgType::Cfg;
        out.cfg.pid = doc["pid"] | 0x0C;
        copyStr(out.cfg.btName, sizeof(out.cfg.btName), doc["btName"] | "OBDII");
        copyStr(out.cfg.btMac, sizeof(out.cfg.btMac), doc["btMac"] | "");
        copyStr(out.cfg.btPin, sizeof(out.cfg.btPin), doc["btPin"] | "1234");
        out.cfg.tankL = doc["tankL"] | 50.0f;
        return true;
    }
    if (std::strcmp(t, "cmd") == 0) {
        out.type = ProtoMsgType::Cmd;
        copyStr(out.cmd.op, sizeof(out.cmd.op), doc["op"] | "");
        return true;
    }
    return false;
}

}  // namespace ProtoFrame
