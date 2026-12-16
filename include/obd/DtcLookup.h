#pragma once

#include <cstddef>
#include <cstdint>

namespace DtcLookup {

/// Packs a 5-character SAE J2012 code (e.g. "P0174") into its 16-bit representation.
bool packCode(const char* code5, uint16_t& outPacked);

/// Unpacks a 16-bit SAE J2012 code into a null-terminated 5-character string.
void unpackCode(uint16_t packed, char outCode5[6]);

/// Looks up the plain-English description. Returns true on exact generic SAE match,
/// or false after writing a guaranteed non-empty manufacturer/category fallback.
bool lookupDescription(uint16_t packed, char* outBuf, size_t outCap);

/// Returns total PROGMEM flash bytes occupied by the generated DTC table.
size_t tableSizeBytes();

}  // namespace DtcLookup
