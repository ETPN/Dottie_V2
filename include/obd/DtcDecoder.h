#pragma once

#include <cstddef>
#include <cstdint>

#include "ObdTypes.h"

namespace DtcDecoder {

/// Extracts packed 16-bit SAE DTC codes from raw Mode 03 (0x43) or Mode 07 (0x47) bytes.
/// Skips 0x0000 padding pairs and deduplicates within the list.
size_t parseModeBytes(uint8_t modeResponseByte, const uint8_t* bytes, size_t len,
                      bool isCanCountPrefixed, uint16_t* outPacked, size_t maxCodes);

/// Merges Confirmed (Mode 03) and Pending (Mode 07) packed codes into ObdDtcEntry list.
/// Confirmed ('C') takes precedence if a code appears in both lists.
size_t mergeConfirmedAndPending(const uint16_t* confirmed, size_t cCount,
                                const uint16_t* pending, size_t pCount,
                                ObdDtcEntry* outEntries, size_t maxEntries,
                                uint16_t& outTotalCount);

}  // namespace DtcDecoder
