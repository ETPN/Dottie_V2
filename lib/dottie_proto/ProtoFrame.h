#pragma once

#include <cstddef>
#include <cstdint>

#include "ObdTypes.h"

namespace ProtoFrame {

constexpr size_t kMaxFrameLen = 1536;

/// Wraps a compact JSON string in `<json>*<4-hex-CRC16>\n`.
bool encode(const char* json, char* out, size_t outCap);

/// Validates line length, trailing CRC-16, and returns the JSON slice.
bool validateAndExtract(const char* line, size_t len, const char*& jsonStart, size_t& jsonLen);

bool encodeStatus(const ObdStatusMsg& msg, char* out, size_t outCap);
bool encodePid(const ObdPidMsg& msg, char* out, size_t outCap);
bool encodeDtc(const ObdDtcMsg& msg, char* out, size_t outCap);
bool encodeAck(const ObdAckMsg& msg, char* out, size_t outCap);
bool encodeCfg(const ObdCfgMsg& msg, char* out, size_t outCap);
bool encodeCmd(const ObdCmdMsg& msg, char* out, size_t outCap);

/// Validates CRC-16 and decodes a single NDJSON line into ProtoMessage.
bool decodeLine(const char* line, size_t len, ProtoMessage& out);

}  // namespace ProtoFrame
