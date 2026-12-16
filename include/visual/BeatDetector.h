#pragma once

#include <cstddef>
#include <cstdint>

struct BeatResult {
    float level;
    bool beat;
    bool musicActive;
};

class BeatDetector {
public:
    BeatResult processBlock(const uint16_t* samples,
                            size_t count,
                            float sensitivity,
                            uint32_t nowMs);

private:
    float rollingAvg_ = 50.0f;
    uint32_t lastBeatMs_ = 0;
    uint32_t prevBeatIntervalMs_ = 0;
    uint8_t beatStreak_ = 0;
    bool hasBeat_ = false;
    bool musicConfirmed_ = false;
};
