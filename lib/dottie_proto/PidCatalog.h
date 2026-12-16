#pragma once

#include <cstddef>
#include <cstdint>

struct PidMeta {
    uint8_t id;
    const char* shortName;
    const char* metricUnit;
    const char* imperialUnit;
    float minVal;
    float maxVal;
    float warnVal;
    bool warnLow;
    uint8_t decimals;
};

namespace PidCatalog {

size_t count();
const PidMeta* byIndex(size_t idx);
const PidMeta* findById(uint8_t pid);

/// Decodes Mode 01 response data bytes (starting at byte A, after 41 <pid>) into canonical SI/metric value.
bool decodeMode01(uint8_t pid, const uint8_t* data, size_t len, float& outSiVal);

/// Converts canonical SI/metric value to display units (Imperial when imperial=true).
float toDisplayValue(uint8_t pid, float siVal, bool imperial);

/// Returns unit label for the given PID and unit preference.
const char* unitLabel(uint8_t pid, bool imperial);

/// Checks a 24-hex-char (0100+0120+0140) bitmask; always returns true for 0xFE (ATRV).
bool isSupportedInMask(const char* sup24Hex, uint8_t pid);

/// Returns true if pid is a derived trip-computer virtual PID (0xF0-0xF3).
bool isDerivedPid(uint8_t pid);

}  // namespace PidCatalog
