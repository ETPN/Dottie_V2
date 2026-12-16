#pragma once

#include <TinyGPSPlus.h>
#include <cstdint>

#include "BeatDetector.h"
#include "ChimeDetector.h"
#include "ConfigModel.h"
#include "ImuFilter.h"
#include "SensorSnapshot.h"
#include "SimulatorOverride.h"

enum class ButtonAction : uint8_t {
    None = 0,
    ShortPress,
    LongPress,
    DoublePress
};

class SensorHub {
public:
    void begin(const DottieConfig& cfg);
    void update(const DottieConfig& cfg, uint32_t nowMs, bool speakerActive = false);
    const SensorSnapshot& snapshot() const;
    bool calibrateImuNow(DottieConfig& cfg);
    ButtonAction pollButton(uint32_t nowMs);
    SimulatorOverride& simulator();
    void startChimeLearn(uint32_t nowMs);
    bool isChimeLearning() const;
    bool consumeLearnedChime(uint16_t& outFreqHz);
    const char* micSourceName() const;
    const char* imuName() const;

private:
    bool probeImu();
#ifndef DOTTIE_BOARD_S3_185
    bool initMpu6050(uint8_t addr);
    void initEsp32I2sMic();
#else
    bool initQmi8658(uint8_t addr);
    void initS3Mic();
#endif
    bool readRawImu(float& xG, float& yG, float& zG);
    void updateImu(const DottieConfig& cfg, uint32_t nowMs);
    void updateMic(const DottieConfig& cfg, uint32_t nowMs, bool micGated);
    void updateGps(uint32_t nowMs);

    ImuFilter imuFilter_;
    BeatDetector beatDetector_;
    ChimeDetector chimeDetector_;
    SimulatorOverride simulator_;
    TinyGPSPlus gps_;

    SensorSnapshot baseSnap_{};
    SensorSnapshot snapshot_{};

    uint8_t imuAddr_ = 0;
    uint8_t imuFailCount_ = 0;
    uint32_t lastImuMs_ = 0;
    uint32_t lastImuProbeMs_ = 0;
    uint32_t lastMicMs_ = 0;
    uint8_t micValidCount_ = 0;
    uint8_t micInvalidCount_ = 0;
    bool chimeLearnCompleted_ = false;
    uint16_t chimeLearnedFreqHz_ = 0;
    bool micGateActive_ = false;
    uint32_t micGateUntilMs_ = 0;
    uint32_t lastGpsPassedChecksums_ = 0;
    uint32_t lastGpsSentenceMs_ = 0;
    bool gpsSeenValidSentence_ = false;
#ifndef DOTTIE_BOARD_S3_185
    bool i2sMicDriverReady_ = false;
    bool i2sMicDetected_ = false;
    uint8_t i2sValidCount_ = 0;
    uint8_t i2sInvalidCount_ = 0;
    uint32_t lastAnalogMicMs_ = 0;
#else
    bool s3MicReady_ = false;
    int s3MicPort_ = 1;
#endif

    // Button debounce & multi-action state
    bool lastRawPressed_ = false;
    bool stablePressed_ = false;
    uint32_t lastDebounceMs_ = 0;
    uint32_t pressStartMs_ = 0;
    uint32_t lastReleaseMs_ = 0;
    bool longPressFired_ = false;
    bool pendingSingleClick_ = false;
};
