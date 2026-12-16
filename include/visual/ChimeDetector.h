#pragma once

#include <cstddef>
#include <cstdint>

struct ChimeResult {
    bool chimeActive = false;
    uint16_t detectedFreqHz = 0;
    bool learning = false;
    bool learnCompleted = false;
    uint16_t learnedFreqHz = 0;
};

class ChimeDetector {
public:
    static constexpr size_t kNumBins = 23;
    static constexpr uint16_t kMinFreqHz = 750;
    static constexpr uint16_t kMaxFreqHz = 3500;
    static constexpr uint16_t kStepFreqHz = 125;

    void startLearn(uint32_t nowMs);
    void cancelLearn();
    bool isLearning() const { return learning_; }

    ChimeResult processBlock(const uint16_t* samples,
                             size_t count,
                             float sampleRateHz,
                             uint16_t targetFreqHz,
                             float sensitivity,
                             uint32_t nowMs);

private:
    static float goertzelMagSq(const uint16_t* samples,
                               size_t count,
                               float mean,
                               float freqHz,
                               float sampleRateHz);

    bool learning_ = false;
    uint32_t learnStartMs_ = 0;
    uint8_t learnVotes_[kNumBins]{};

    bool hasOnset_ = false;
    uint32_t lastOnsetMs_ = 0;
    uint16_t lastOnsetFreqHz_ = 0;
    uint32_t lastToneMs_ = 0;
    bool hasTone_ = false;
    uint8_t sustainedBlocks_ = 0;
    uint16_t sustainFreqHz_ = 0;
    bool currentDingCounted_ = false;
    uint8_t onsetStreak_ = 0;

    bool chimeActive_ = false;
    uint32_t lastChimeMs_ = 0;
    uint16_t activeFreqHz_ = 0;
};
