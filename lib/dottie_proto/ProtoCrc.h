#pragma once

#include <cstddef>
#include <cstdint>

namespace ProtoCrc {

/// Computes CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over data.
uint16_t ccittFalse(const uint8_t* data, size_t len);

}  // namespace ProtoCrc
