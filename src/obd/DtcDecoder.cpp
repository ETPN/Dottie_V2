#include "DtcDecoder.h"

#include "DtcLookup.h"

namespace DtcDecoder {
namespace {

bool containsPacked(const uint16_t* arr, size_t count, uint16_t code) {
    for (size_t i = 0; i < count; ++i) {
        if (arr[i] == code) {
            return true;
        }
    }
    return false;
}

void addEntry(uint16_t packed, char status, ObdDtcEntry* outEntries,
              size_t maxEntries, size_t& outCount, uint16_t& totalCount) {
    ++totalCount;
    if (outCount >= maxEntries) {
        return;
    }
    ObdDtcEntry& e = outEntries[outCount++];
    DtcLookup::unpackCode(packed, e.code);
    e.status = status;
    DtcLookup::lookupDescription(packed, e.desc, sizeof(e.desc));
}

}  // namespace

size_t parseModeBytes(uint8_t modeResponseByte, const uint8_t* bytes, size_t len,
                      bool isCanCountPrefixed, uint16_t* outPacked, size_t maxCodes) {
    if (bytes == nullptr || outPacked == nullptr || len < 3 || maxCodes == 0) {
        return 0;
    }
    if (bytes[0] != modeResponseByte) {
        return 0;
    }

    size_t pos = 1;
    size_t expectedLimit = maxCodes;
    if (isCanCountPrefixed) {
        // CAN ISO 15765-4 puts a 1-byte DTC count right after 0x43 / 0x47
        const size_t canCount = bytes[1];
        pos = 2;
        if (canCount == 0) {
            return 0;
        }
        if (canCount < expectedLimit) {
            expectedLimit = canCount;
        }
    }

    size_t count = 0;
    while ((pos + 1) < len && count < expectedLimit) {
        const uint16_t packed = static_cast<uint16_t>((static_cast<uint16_t>(bytes[pos]) << 8) | bytes[pos + 1]);
        pos += 2;
        if (packed == 0x0000u) {
            continue;
        }
        if (!containsPacked(outPacked, count, packed)) {
            outPacked[count++] = packed;
        }
    }
    return count;
}

size_t mergeConfirmedAndPending(const uint16_t* confirmed, size_t cCount,
                                const uint16_t* pending, size_t pCount,
                                ObdDtcEntry* outEntries, size_t maxEntries,
                                uint16_t& outTotalCount) {
    outTotalCount = 0;
    if (outEntries == nullptr || maxEntries == 0) {
        return 0;
    }
    size_t outCount = 0;

    if (confirmed != nullptr) {
        for (size_t i = 0; i < cCount; ++i) {
            if (confirmed[i] == 0x0000u) continue;
            if (!containsPacked(confirmed, i, confirmed[i])) {
                addEntry(confirmed[i], 'C', outEntries, maxEntries, outCount, outTotalCount);
            }
        }
    }

    if (pending != nullptr) {
        for (size_t i = 0; i < pCount; ++i) {
            if (pending[i] == 0x0000u) continue;
            if (confirmed != nullptr && containsPacked(confirmed, cCount, pending[i])) {
                continue;
            }
            if (!containsPacked(pending, i, pending[i])) {
                addEntry(pending[i], 'P', outEntries, maxEntries, outCount, outTotalCount);
            }
        }
    }

    return outCount;
}

}  // namespace DtcDecoder
