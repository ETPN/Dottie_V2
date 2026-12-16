#pragma once

#include <cstddef>
#include <cstdint>

enum class DisplayMode : uint8_t {
    Companion = 0,
    WantedPid = 1,
    DtcViewer = 2
};

enum class DimMode : uint8_t {
    Manual = 0,
    AutoGps = 1
};

enum class ThemeId : uint8_t {
    CyberCyan = 0,
    JdmRed = 1,
    SakuraPink = 2,
    MatrixGreen = 3,
    Amber = 4,
    Custom = 5
};

enum class FaceStyle : uint8_t {
    Classic = 0,
    Anime = 1,
    CustomGif = 2,
    Buddy = 3
};

enum class SpeedUnit : uint8_t {
    Mph = 0,
    Kmh = 1
};

enum class DanceStyle : uint8_t {
    Equalizer = 0,
    Groove = 1,
    Rave = 2,
    Random = 3
};

struct DottieConfig {
    char apSsid[33];
    char apPass[65];
    char staSsid[33];
    char staPass[65];
    char otaCheckUrl[129];

    DisplayMode mode;
    DimMode dimMode;
    bool manualNight;
    uint8_t dayBrightness;
    uint8_t nightBrightness;
    ThemeId theme;
    uint32_t customAccentRgb;
    uint32_t customEyeRgb;
    FaceStyle faceStyle;
    char gifPack[25];
    uint8_t rotation;
    uint16_t autoOffMinutes;

    float brakeThresholdG;
    float accelThresholdG;
    float cornerThresholdG;
    bool flipLon;
    bool flipLat;
    float calBaseX;
    float calBaseY;
    float calBaseZ;

    bool danceEnabled;
    DanceStyle danceStyle;
    float micSensitivity;
    bool chimeEnabled;
    uint16_t chimeFreqHz;

    SpeedUnit speedUnit;
    bool speedoShowFace;
    float highwayThresholdKmh;
    bool buzzerEnabled;

    uint8_t wantedPid;
    float tankCapacityL;
    char btName[33];
    char btMac[18];
    char btPin[9];
};

DottieConfig makeDefaultConfig();
void sanitizeConfig(DottieConfig& cfg);
bool parseHexRgb(const char* str, uint32_t& outRgb);
void formatHexRgb(uint32_t rgb, char* out, size_t outSize);
bool isValidApPassphrase(const char* pass);
