#include "PidCatalog.h"

#include <cmath>
#include <cstring>

namespace PidCatalog {
namespace {

constexpr PidMeta kCatalog[] = {
    {0x0C, "RPM",      "RPM",  "RPM",  0.0f,   8000.0f, 6500.0f, false, 0},
    {0x0D, "SPEED",    "KM/H", "MPH",  0.0f,   220.0f,  999.0f,  false, 0},
    {0x05, "COOLANT",  "C",    "F",    -40.0f, 130.0f,  105.0f,  false, 0},
    {0x0F, "INTAKE",   "C",    "F",    -40.0f, 100.0f,  999.0f,  false, 0},
    {0x11, "THROTTLE", "%",    "%",    0.0f,   100.0f,  999.0f,  false, 0},
    {0x04, "LOAD",     "%",    "%",    0.0f,   100.0f,  999.0f,  false, 0},
    {0x0B, "MAP",      "kPa",  "PSI",  0.0f,   255.0f,  999.0f,  false, 1},
    {0x0E, "TIMING",   "deg",  "deg",  -64.0f, 63.5f,   999.0f,  false, 1},
    {0x10, "MAF",      "g/s",  "g/s",  0.0f,   300.0f,  999.0f,  false, 1},
    {0x2F, "FUEL",     "%",    "%",    0.0f,   100.0f,  15.0f,   true,  0},
    {0x42, "ECU VOLT", "V",    "V",    10.0f,  16.0f,   11.8f,   true,  1},
    {0x06, "STFT B1",  "%",    "%",    -30.0f, 30.0f,   999.0f,  false, 1},
    {0x07, "LTFT B1",  "%",    "%",    -30.0f, 30.0f,   999.0f,  false, 1},
    {0x08, "STFT B2",  "%",    "%",    -30.0f, 30.0f,   999.0f,  false, 1},
    {0x09, "LTFT B2",  "%",    "%",    -30.0f, 30.0f,   999.0f,  false, 1},
    {0x46, "AMBIENT",  "C",    "F",    -40.0f, 60.0f,   999.0f,  false, 0},
    {0xFE, "ADAPTER V","V",    "V",    10.0f,  16.0f,   11.8f,   true,  1},
    {0xF0, "INST ECON","KM/L", "MPG",  0.0f,   25.0f,   999.0f,  false, 1},
    {0xF1, "AVG ECON", "KM/L", "MPG",  0.0f,   25.0f,   999.0f,  false, 1},
    {0xF2, "RANGE",    "KM",   "MI",   0.0f,   700.0f,  80.0f,   true,  0},
    {0xF3, "FUEL RATE","L/H",  "GPH",  0.0f,   25.0f,   999.0f,  false, 1},
};

int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

}  // namespace

size_t count() {
    return sizeof(kCatalog) / sizeof(kCatalog[0]);
}

const PidMeta* byIndex(size_t idx) {
    if (idx >= count()) {
        return nullptr;
    }
    return &kCatalog[idx];
}

const PidMeta* findById(uint8_t pid) {
    for (size_t i = 0; i < count(); ++i) {
        if (kCatalog[i].id == pid) {
            return &kCatalog[i];
        }
    }
    return nullptr;
}

bool decodeMode01(uint8_t pid, const uint8_t* data, size_t len, float& outSiVal) {
    if (data == nullptr || len < 1) {
        return false;
    }
    const float a = static_cast<float>(data[0]);
    const float b = (len >= 2) ? static_cast<float>(data[1]) : 0.0f;

    switch (pid) {
        case 0x0C:
            if (len < 2) return false;
            outSiVal = (a * 256.0f + b) * 0.25f;
            return true;
        case 0x0D:
        case 0x0B:
            outSiVal = a;
            return true;
        case 0x05:
        case 0x0F:
        case 0x46:
            outSiVal = a - 40.0f;
            return true;
        case 0x11:
        case 0x04:
        case 0x2F:
            outSiVal = (a * 100.0f) / 255.0f;
            return true;
        case 0x0E:
            outSiVal = (a * 0.5f) - 64.0f;
            return true;
        case 0x10:
            if (len < 2) return false;
            outSiVal = (a * 256.0f + b) * 0.01f;
            return true;
        case 0x42:
            if (len < 2) return false;
            outSiVal = (a * 256.0f + b) * 0.001f;
            return true;
        case 0x06:
        case 0x07:
        case 0x08:
        case 0x09:
            outSiVal = (a - 128.0f) * (100.0f / 128.0f);
            return true;
        default:
            return false;
    }
}

float toDisplayValue(uint8_t pid, float siVal, bool imperial) {
    if (!imperial || !std::isfinite(siVal)) {
        return siVal;
    }
    switch (pid) {
        case 0x05:
        case 0x0F:
        case 0x46:
            return siVal * 1.8f + 32.0f;
        case 0x0D:
            return siVal * 0.621371f;
        case 0x0B:
            return siVal * 0.145038f;
        case 0xF0:
        case 0xF1:
            return siVal * 2.3521458f;
        case 0xF2:
            return siVal * 0.621371f;
        case 0xF3:
            return siVal * 0.26417205f;
        default:
            return siVal;
    }
}

const char* unitLabel(uint8_t pid, bool imperial) {
    const PidMeta* m = findById(pid);
    if (m == nullptr) {
        return "";
    }
    return imperial ? m->imperialUnit : m->metricUnit;
}

bool isDerivedPid(uint8_t pid) {
    return pid >= 0xF0u && pid <= 0xF3u;
}

bool isSupportedInMask(const char* sup24Hex, uint8_t pid) {
    if (pid == 0xFE) {
        return true;
    }
    if (pid == 0xF0 || pid == 0xF1) {
        return isSupportedInMask(sup24Hex, 0x0D) && isSupportedInMask(sup24Hex, 0x10);
    }
    if (pid == 0xF2) {
        return isSupportedInMask(sup24Hex, 0x0D) && isSupportedInMask(sup24Hex, 0x10) &&
               isSupportedInMask(sup24Hex, 0x2F);
    }
    if (pid == 0xF3) {
        return isSupportedInMask(sup24Hex, 0x10);
    }
    if (sup24Hex == nullptr || pid == 0 || pid > 0x60) {
        return false;
    }
    const size_t len = std::strlen(sup24Hex);
    const size_t bitIdx = static_cast<size_t>(pid - 1u);
    const size_t nibbleIdx = bitIdx / 4u;
    if (nibbleIdx >= len) {
        return false;
    }
    const int nib = hexNibble(sup24Hex[nibbleIdx]);
    if (nib < 0) {
        return false;
    }
    const uint8_t bitInNibble = static_cast<uint8_t>(3u - (bitIdx % 4u));
    return (nib & (1u << bitInNibble)) != 0;
}

}  // namespace PidCatalog
