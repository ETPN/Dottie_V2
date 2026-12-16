#include "AppVersion.h"
#include "ConfigModel.h"
#include "GifSlot.h"
#include "PidCatalog.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {

void copyStringSafe(char* dst, size_t dstSize, const char* src) {
    if (dstSize == 0) {
        return;
    }
    std::strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

float clampFloat(float value, float minVal, float maxVal, float fallback) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    if (value < minVal) {
        return minVal;
    }
    if (value > maxVal) {
        return maxVal;
    }
    return value;
}

float finiteOrDefault(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

}  // namespace

DottieConfig makeDefaultConfig() {
    DottieConfig cfg{};
    copyStringSafe(cfg.apSsid, sizeof(cfg.apSsid), "Dottie-V2");
    cfg.apPass[0] = '\0';
    cfg.staSsid[0] = '\0';
    cfg.staPass[0] = '\0';
    copyStringSafe(cfg.otaCheckUrl, sizeof(cfg.otaCheckUrl), AppVersion::kDefaultOtaManifestUrl);

    cfg.mode = DisplayMode::Companion;
    cfg.dimMode = DimMode::Manual;
    cfg.manualNight = false;
    cfg.dayBrightness = 220;
    cfg.nightBrightness = 60;
    cfg.theme = ThemeId::CyberCyan;
    cfg.customAccentRgb = 0x00E5FFu;
    cfg.customEyeRgb = 0xFFFFFFu;
    cfg.faceStyle = FaceStyle::Buddy;
    cfg.gifPack[0] = '\0';
    cfg.rotation = 0;
    cfg.autoOffMinutes = 5;

    cfg.brakeThresholdG = 0.45f;
    cfg.accelThresholdG = 0.40f;
    cfg.cornerThresholdG = 0.45f;
    cfg.flipLon = false;
    cfg.flipLat = false;
    cfg.calBaseX = 0.0f;
    cfg.calBaseY = 0.0f;
    cfg.calBaseZ = 1.0f;

    cfg.danceEnabled = true;
    cfg.danceStyle = DanceStyle::Equalizer;
    cfg.micSensitivity = 1.0f;
    cfg.chimeEnabled = true;
    cfg.chimeFreqHz = 0;

    cfg.speedUnit = SpeedUnit::Mph;
    cfg.speedoShowFace = true;
    cfg.highwayThresholdKmh = 96.5f;
    cfg.buzzerEnabled = true;

    cfg.wantedPid = 0x0C;
    cfg.tankCapacityL = 50.0f;
    copyStringSafe(cfg.btName, sizeof(cfg.btName), "OBDII");
    cfg.btMac[0] = '\0';
    copyStringSafe(cfg.btPin, sizeof(cfg.btPin), "1234");

    return cfg;
}

void sanitizeConfig(DottieConfig& cfg) {
    cfg.apSsid[sizeof(cfg.apSsid) - 1] = '\0';
    cfg.apPass[sizeof(cfg.apPass) - 1] = '\0';
    if (!isValidApPassphrase(cfg.apPass)) {
        cfg.apPass[0] = '\0';
    }
    cfg.staSsid[sizeof(cfg.staSsid) - 1] = '\0';
    cfg.staPass[sizeof(cfg.staPass) - 1] = '\0';
    cfg.otaCheckUrl[sizeof(cfg.otaCheckUrl) - 1] = '\0';

    if (cfg.apSsid[0] == '\0') {
        copyStringSafe(cfg.apSsid, sizeof(cfg.apSsid), "Dottie-V2");
    }

    if (static_cast<uint8_t>(cfg.mode) > static_cast<uint8_t>(DisplayMode::DtcViewer)) {
        cfg.mode = DisplayMode::Companion;
    }
    if (static_cast<uint8_t>(cfg.dimMode) > static_cast<uint8_t>(DimMode::AutoGps)) {
        cfg.dimMode = DimMode::Manual;
    }
    if (static_cast<uint8_t>(cfg.theme) > static_cast<uint8_t>(ThemeId::Custom)) {
        cfg.theme = ThemeId::CyberCyan;
    }
    cfg.customAccentRgb &= 0xFFFFFFu;
    cfg.customEyeRgb &= 0xFFFFFFu;
    if (static_cast<uint8_t>(cfg.faceStyle) > static_cast<uint8_t>(FaceStyle::Buddy)) {
        cfg.faceStyle = FaceStyle::Buddy;
    }
    cfg.gifPack[sizeof(cfg.gifPack) - 1] = '\0';
    if (cfg.gifPack[0] != '\0' && !GifSlot::isValidPackId(cfg.gifPack)) {
        cfg.gifPack[0] = '\0';
    }
    if (static_cast<uint8_t>(cfg.speedUnit) > static_cast<uint8_t>(SpeedUnit::Kmh)) {
        cfg.speedUnit = SpeedUnit::Mph;
    }
    if (static_cast<uint8_t>(cfg.danceStyle) > static_cast<uint8_t>(DanceStyle::Random)) {
        cfg.danceStyle = DanceStyle::Equalizer;
    }

    if (cfg.dayBrightness < 15) {
        cfg.dayBrightness = 15;
    }
    if (cfg.nightBrightness < 5) {
        cfg.nightBrightness = 5;
    }
    if (cfg.rotation > 3) {
        cfg.rotation = 3;
    }
    if (cfg.autoOffMinutes > 60u) {
        cfg.autoOffMinutes = 60u;
    }

    cfg.brakeThresholdG = clampFloat(cfg.brakeThresholdG, 0.15f, 2.5f, 0.45f);
    cfg.accelThresholdG = clampFloat(cfg.accelThresholdG, 0.15f, 2.5f, 0.40f);
    cfg.cornerThresholdG = clampFloat(cfg.cornerThresholdG, 0.15f, 2.5f, 0.45f);

    cfg.calBaseX = finiteOrDefault(cfg.calBaseX, 0.0f);
    cfg.calBaseY = finiteOrDefault(cfg.calBaseY, 0.0f);
    cfg.calBaseZ = finiteOrDefault(cfg.calBaseZ, 1.0f);

    cfg.micSensitivity = clampFloat(cfg.micSensitivity, 0.2f, 3.0f, 1.0f);
    if (cfg.chimeFreqHz != 0u && (cfg.chimeFreqHz < 750u || cfg.chimeFreqHz > 3500u)) {
        cfg.chimeFreqHz = 0u;
    }
    cfg.highwayThresholdKmh = clampFloat(cfg.highwayThresholdKmh, 30.0f, 250.0f, 96.5f);

    if (PidCatalog::findById(cfg.wantedPid) == nullptr) {
        cfg.wantedPid = 0x0C;
    }
    cfg.tankCapacityL = clampFloat(cfg.tankCapacityL, 15.0f, 200.0f, 50.0f);
    cfg.btName[sizeof(cfg.btName) - 1] = '\0';
    if (cfg.btName[0] == '\0') {
        copyStringSafe(cfg.btName, sizeof(cfg.btName), "OBDII");
    }
    cfg.btMac[sizeof(cfg.btMac) - 1] = '\0';
    cfg.btPin[sizeof(cfg.btPin) - 1] = '\0';
    if (cfg.btPin[0] == '\0') {
        copyStringSafe(cfg.btPin, sizeof(cfg.btPin), "1234");
    }
}

bool parseHexRgb(const char* str, uint32_t& outRgb) {
    if (str == nullptr) {
        return false;
    }
    if (str[0] == '#') {
        ++str;
    }
    if (std::strlen(str) != 6u) {
        return false;
    }
    uint32_t val = 0;
    for (size_t i = 0; i < 6u; ++i) {
        const char ch = str[i];
        uint32_t nibble = 0;
        if (ch >= '0' && ch <= '9') {
            nibble = static_cast<uint32_t>(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            nibble = static_cast<uint32_t>(ch - 'a' + 10);
        } else if (ch >= 'A' && ch <= 'F') {
            nibble = static_cast<uint32_t>(ch - 'A' + 10);
        } else {
            return false;
        }
        val = (val << 4) | nibble;
    }
    outRgb = val & 0xFFFFFFu;
    return true;
}

void formatHexRgb(uint32_t rgb, char* out, size_t outSize) {
    if (out == nullptr || outSize == 0u) {
        return;
    }
    const uint32_t masked = rgb & 0xFFFFFFu;
    std::snprintf(out, outSize, "#%06X", static_cast<unsigned>(masked));
}

bool isValidApPassphrase(const char* pass) {
    if (pass == nullptr || pass[0] == '\0') {
        return true;
    }
    const size_t len = std::strlen(pass);
    if (len < 8u || len > 63u) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        const uint8_t b = static_cast<uint8_t>(pass[i]);
        if (b < 0x20u || b > 0x7Eu) {
            return false;
        }
    }
    return true;
}
