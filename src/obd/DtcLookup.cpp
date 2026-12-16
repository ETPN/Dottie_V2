#include "DtcLookup.h"

#include <cstdio>
#include <cstring>

#ifndef DOTTIE_NATIVE_TEST
#include <pgmspace.h>
#else
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*(reinterpret_cast<const uint8_t*>(addr)))
#endif
#ifndef pgm_read_word
#define pgm_read_word(addr) (*(reinterpret_cast<const uint16_t*>(addr)))
#endif
#ifndef pgm_read_dword
#define pgm_read_dword(addr) (*(reinterpret_cast<const uint32_t*>(addr)))
#endif
#endif

namespace DtcTableData {
extern const size_t kCount;
extern const size_t kTokenCount;
extern const size_t kTotalFlashBytes;
extern const uint16_t kCodes[];
extern const uint32_t kOffsets[];
extern const uint8_t kBlob[];
extern const uint16_t kTokenOffsets[];
extern const uint8_t kTokenBlob[];
}  // namespace DtcTableData

namespace DtcLookup {
namespace {

int hexNib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

void writeFallback(uint16_t packed, char* outBuf, size_t outCap) {
    if (outBuf == nullptr || outCap == 0) {
        return;
    }
    const uint8_t sys = static_cast<uint8_t>((packed >> 14) & 0x03u);
    const char* msg = "Manufacturer Powertrain Code";
    switch (sys) {
        case 0: msg = "Manufacturer Powertrain Code"; break;
        case 1: msg = "Manufacturer Chassis Code"; break;
        case 2: msg = "Manufacturer Body Code"; break;
        case 3: msg = "Manufacturer Network Code"; break;
        default: break;
    }
    std::strncpy(outBuf, msg, outCap - 1);
    outBuf[outCap - 1] = '\0';
}

}  // namespace

bool packCode(const char* code5, uint16_t& outPacked) {
    if (code5 == nullptr || std::strlen(code5) < 5) {
        return false;
    }
    uint8_t sys = 0;
    switch (code5[0]) {
        case 'P': case 'p': sys = 0; break;
        case 'C': case 'c': sys = 1; break;
        case 'B': case 'b': sys = 2; break;
        case 'U': case 'u': sys = 3; break;
        default: return false;
    }
    const int d1 = hexNib(code5[1]);
    const int d2 = hexNib(code5[2]);
    const int d3 = hexNib(code5[3]);
    const int d4 = hexNib(code5[4]);
    if (d1 < 0 || d1 > 3 || d2 < 0 || d3 < 0 || d4 < 0) {
        return false;
    }
    outPacked = static_cast<uint16_t>((sys << 14) | (d1 << 12) | (d2 << 8) | (d3 << 4) | d4);
    return true;
}

void unpackCode(uint16_t packed, char outCode5[6]) {
    if (outCode5 == nullptr) {
        return;
    }
    static constexpr char kSysChars[4] = {'P', 'C', 'B', 'U'};
    static constexpr char kHex[17] = "0123456789ABCDEF";
    outCode5[0] = kSysChars[(packed >> 14) & 0x03u];
    outCode5[1] = kHex[(packed >> 12) & 0x03u];
    outCode5[2] = kHex[(packed >> 8) & 0x0Fu];
    outCode5[3] = kHex[(packed >> 4) & 0x0Fu];
    outCode5[4] = kHex[packed & 0x0Fu];
    outCode5[5] = '\0';
}

bool lookupDescription(uint16_t packed, char* outBuf, size_t outCap) {
    if (outBuf == nullptr || outCap == 0) {
        return false;
    }
    size_t lo = 0;
    size_t hi = DtcTableData::kCount;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2u;
        const uint16_t midCode = pgm_read_word(&DtcTableData::kCodes[mid]);
        if (midCode < packed) {
            lo = mid + 1u;
        } else if (midCode > packed) {
            hi = mid;
        } else {
            uint32_t offset = pgm_read_dword(&DtcTableData::kOffsets[mid]);
            size_t outPos = 0;
            while (outPos + 1 < outCap) {
                const uint8_t b = pgm_read_byte(&DtcTableData::kBlob[offset++]);
                if (b == 0) {
                    break;
                }
                if ((b & 0x80u) != 0u) {
                    const uint8_t tokIdx = static_cast<uint8_t>(b & 0x7Fu);
                    if (tokIdx < DtcTableData::kTokenCount) {
                        uint16_t tokOff = pgm_read_word(&DtcTableData::kTokenOffsets[tokIdx]);
                        while (outPos + 1 < outCap) {
                            const uint8_t tb = pgm_read_byte(&DtcTableData::kTokenBlob[tokOff++]);
                            if (tb == 0) {
                                break;
                            }
                            outBuf[outPos++] = static_cast<char>(tb);
                        }
                    }
                } else {
                    outBuf[outPos++] = static_cast<char>(b);
                }
            }
            outBuf[outPos] = '\0';
            return true;
        }
    }

    writeFallback(packed, outBuf, outCap);
    return false;
}

size_t tableSizeBytes() {
    return DtcTableData::kTotalFlashBytes;
}

}  // namespace DtcLookup
