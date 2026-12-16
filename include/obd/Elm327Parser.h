#pragma once

#include <cstddef>
#include <cstdint>

enum class ElmParseStatus : uint8_t {
    Ok = 0,
    NoData,
    BusError,
    UnknownCmd,
    Empty
};

namespace Elm327Parser {

/// Strips clone echoes, spaces, SEARCHING..., BUS INIT, and CAN ISO-TP frame prefixes (0:/1:/2:)
/// and extracts contiguous hex bytes.
ElmParseStatus sanitizeAndExtractBytes(const char* raw, uint8_t* outBytes, size_t maxBytes,
                                       size_t& outLen, bool& outIsCanMultiFrame);

/// Parses `ATRV` adapter voltage strings (e.g. "13.8V" or "13.8") into float volts.
bool parseAtrv(const char* raw, float& outVolts);

/// Extracts MIL (Check Engine Light) bit from Mode 01 PID 01 response bytes (41 01 A ...).
bool parseMilStatus(const uint8_t* mode0101Bytes, size_t len, bool& outMil);

}  // namespace Elm327Parser
