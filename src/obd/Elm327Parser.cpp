#include "Elm327Parser.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace Elm327Parser {
namespace {

int hexNib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool containsToken(const char* haystack, const char* needle) {
    return std::strstr(haystack, needle) != nullptr;
}

}  // namespace

ElmParseStatus sanitizeAndExtractBytes(const char* raw, uint8_t* outBytes, size_t maxBytes,
                                       size_t& outLen, bool& outIsCanMultiFrame) {
    outLen = 0;
    outIsCanMultiFrame = false;
    if (raw == nullptr || outBytes == nullptr || maxBytes == 0) {
        return ElmParseStatus::Empty;
    }

    char upper[512]{};
    const size_t rawLen = std::strlen(raw);
    const size_t copyLen = (rawLen < sizeof(upper) - 1) ? rawLen : (sizeof(upper) - 1);
    for (size_t i = 0; i < copyLen; ++i) {
        upper[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(raw[i])));
    }
    upper[copyLen] = '\0';

    if (containsToken(upper, "NO DATA")) return ElmParseStatus::NoData;
    if (containsToken(upper, "UNABLE TO CONNECT") ||
        containsToken(upper, "CAN ERROR") ||
        containsToken(upper, "BUS ERROR") ||
        containsToken(upper, "BUS INIT: ERROR") ||
        containsToken(upper, "STOPPED") ||
        containsToken(upper, "FB ERROR")) {
        return ElmParseStatus::BusError;
    }

    char hexChars[512]{};
    size_t hexCount = 0;
    uint8_t firstServiceByte = 0;
    size_t hexLineCount = 0;

    const char* p = upper;
    while (*p != '\0') {
        while (*p == '\r' || *p == '\n' || *p == ' ' || *p == '\t' || *p == '>') {
            ++p;
        }
        if (*p == '\0') break;

        const char* lineEnd = p;
        while (*lineEnd != '\0' && *lineEnd != '\r' && *lineEnd != '\n') {
            ++lineEnd;
        }
        const size_t lineLen = static_cast<size_t>(lineEnd - p);

        // Trim trailing '>' or spaces in line
        size_t effLen = lineLen;
        while (effLen > 0 && (p[effLen - 1] == ' ' || p[effLen - 1] == '>')) {
            --effLen;
        }

        if (effLen > 0) {
            if (effLen == 1 && p[0] == '?') {
                if (hexCount == 0) {
                    return ElmParseStatus::UnknownCmd;
                }
            } else if (std::strncmp(p, "SEARCHING", 9) == 0 ||
                       std::strncmp(p, "BUS INIT", 8) == 0 ||
                       std::strncmp(p, "AT", 2) == 0 ||
                       std::strncmp(p, "ELM", 3) == 0 ||
                       std::strncmp(p, "OK", 2) == 0) {
                // Skip status/echo lines
            } else {
                size_t startIdx = 0;
                // CAN ISO-TP sequence prefix: "0: 43 ..." or "1: ..."
                if (effLen >= 2 && std::isxdigit(static_cast<unsigned char>(p[0])) && p[1] == ':') {
                    outIsCanMultiFrame = true;
                    startIdx = 2;
                }
                // Check if line looks like hex data (all chars are hex or space)
                bool allHexOrSpace = true;
                size_t lineHexNibbles = 0;
                for (size_t i = startIdx; i < effLen; ++i) {
                    if (p[i] == ' ' || p[i] == '\t') continue;
                    if (hexNib(p[i]) < 0) {
                        allHexOrSpace = false;
                        break;
                    }
                    ++lineHexNibbles;
                }
                // Skip echoed OBD request lines like "0105" or "0100" when response follows,
                // or keep response lines starting with '4' (0x41..0x4A) or CAN continuation bytes.
                const bool isEchoedRequest =
                    !outIsCanMultiFrame && (lineHexNibbles == 4 || lineHexNibbles == 2) &&
                    (p[startIdx] == '0') && (lineEnd[0] != '\0');
                if (allHexOrSpace && lineHexNibbles >= 2 && !isEchoedRequest) {
                    size_t copyFrom = startIdx;
                    if (!outIsCanMultiFrame && lineHexNibbles >= 4) {
                        const int b0hi = hexNib(p[startIdx]);
                        const int b0lo = hexNib(p[startIdx + 1]);
                        if (b0hi >= 0 && b0lo >= 0) {
                            const uint8_t svc = static_cast<uint8_t>((b0hi << 4) | b0lo);
                            if (hexLineCount == 0) {
                                firstServiceByte = svc;
                            } else if ((firstServiceByte == 0x43u || firstServiceByte == 0x47u) && svc == firstServiceByte) {
                                // Legacy ISO 9141 / KWP2000 repeats 0x43/0x47 on continuation lines
                                copyFrom = startIdx + 2;
                                while (copyFrom < effLen && (p[copyFrom] == ' ' || p[copyFrom] == '\t')) {
                                    ++copyFrom;
                                }
                            }
                        }
                    }
                    ++hexLineCount;
                    for (size_t i = copyFrom; i < effLen && hexCount + 1 < sizeof(hexChars); ++i) {
                        if (p[i] != ' ' && p[i] != '\t') {
                            hexChars[hexCount++] = p[i];
                        }
                    }
                }
            }
        }
        p = (*lineEnd == '\0') ? lineEnd : (lineEnd + 1);
    }

    if (hexCount < 2) {
        return ElmParseStatus::Empty;
    }
    const size_t pairCount = hexCount / 2u;
    for (size_t i = 0; i < pairCount && outLen < maxBytes; ++i) {
        const int hi = hexNib(hexChars[i * 2u]);
        const int lo = hexNib(hexChars[i * 2u + 1u]);
        if (hi < 0 || lo < 0) break;
        outBytes[outLen++] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return (outLen > 0) ? ElmParseStatus::Ok : ElmParseStatus::Empty;
}

bool parseAtrv(const char* raw, float& outVolts) {
    if (raw == nullptr) return false;
    const char* p = raw;
    while (*p != '\0' && !std::isdigit(static_cast<unsigned char>(*p)) && *p != '.') {
        ++p;
    }
    if (*p == '\0') return false;
    char* endPtr = nullptr;
    const float v = std::strtof(p, &endPtr);
    if (endPtr == p || v < 4.0f || v > 30.0f) {
        return false;
    }
    outVolts = v;
    return true;
}

bool parseMilStatus(const uint8_t* mode0101Bytes, size_t len, bool& outMil) {
    if (mode0101Bytes == nullptr || len < 3 || mode0101Bytes[0] != 0x41 || mode0101Bytes[1] != 0x01) {
        return false;
    }
    outMil = (mode0101Bytes[2] & 0x80u) != 0;
    return true;
}

}  // namespace Elm327Parser
