#include "BeatDetector.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr uint16_t kMinPeakToPeak = 120;
constexpr float kBaselineRms = 50.0f;
constexpr float kMinRollingRms = 55.0f;
constexpr float kMinBeatRms = 130.0f;
constexpr float kMinDeltaRms = 65.0f;
constexpr uint32_t kRefractoryMs = 220u;
constexpr uint32_t kBeatChainWindowMs = 1100u;
constexpr uint32_t kMusicHoldMs = 2200u;

float clampFloat(float val, float lo, float hi, float fallback) {
    if (!std::isfinite(val)) {
        return fallback;
    }
    if (val < lo) {
        return lo;
    }
    if (val > hi) {
        return hi;
    }
    return val;
}

}  // namespace

BeatResult BeatDetector::processBlock(const uint16_t* samples,
                                      size_t count,
                                      float sensitivity,
                                      uint32_t nowMs) {
    if (hasBeat_ && static_cast<uint32_t>(nowMs - lastBeatMs_) >= kMusicHoldMs) {
        hasBeat_ = false;
        musicConfirmed_ = false;
        beatStreak_ = 0;
        prevBeatIntervalMs_ = 0;
    }

    if (samples == nullptr || count == 0) {
        return {0.0f, false, musicConfirmed_};
    }

    const float sens = clampFloat(sensitivity, 0.2f, 3.0f, 1.0f);

    uint16_t minVal = samples[0];
    uint16_t maxVal = samples[0];
    uint64_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint16_t s = samples[i];
        if (s < minVal) {
            minVal = s;
        }
        if (s > maxVal) {
            maxVal = s;
        }
        sum += s;
    }

    const uint16_t peakToPeak = static_cast<uint16_t>(maxVal - minVal);
    if (peakToPeak < kMinPeakToPeak) {
        rollingAvg_ = std::max(kBaselineRms, rollingAvg_ * 0.94f);
        return {0.0f, false, musicConfirmed_};
    }

    const float mean = static_cast<float>(sum) / static_cast<float>(count);
    double sumSq = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const float diff = static_cast<float>(samples[i]) - mean;
        sumSq += static_cast<double>(diff) * static_cast<double>(diff);
    }
    const float rms = std::sqrt(static_cast<float>(sumSq / static_cast<double>(count)));

    const float level = clampFloat((rms * sens) / 512.0f, 0.0f, 1.0f, 0.0f);
    const float threshold = clampFloat(1.85f / sens, 1.35f, 3.5f, 1.85f);
    const float minRms = std::max(55.0f, kMinBeatRms / sens);
    const float minDelta = std::max(35.0f, kMinDeltaRms / sens);

    const bool refractoryOk =
        !hasBeat_ || (static_cast<uint32_t>(nowMs - lastBeatMs_) >= kRefractoryMs);

    bool beat = false;
    if (refractoryOk && rms >= minRms && rms > rollingAvg_ * threshold && (rms - rollingAvg_) >= minDelta) {
        beat = true;
        if (hasBeat_) {
            const uint32_t dt = static_cast<uint32_t>(nowMs - lastBeatMs_);
            if (dt <= kBeatChainWindowMs) {
                if (beatStreak_ < 255u) {
                    ++beatStreak_;
                }
                if (beatStreak_ >= 3u) {
                    bool consistent = true;
                    if (prevBeatIntervalMs_ > 0u) {
                        const int32_t tol = std::max<int32_t>(220, static_cast<int32_t>(prevBeatIntervalMs_ / 2u));
                        const int32_t diff1 = std::abs(static_cast<int32_t>(dt) - static_cast<int32_t>(prevBeatIntervalMs_));
                        const int32_t diff2 = std::abs(static_cast<int32_t>(dt) - static_cast<int32_t>(prevBeatIntervalMs_ * 2u));
                        const int32_t diff3 = std::abs(static_cast<int32_t>(prevBeatIntervalMs_) - static_cast<int32_t>(dt * 2u));
                        consistent = (diff1 <= tol) || (diff2 <= 220) || (diff3 <= 220);
                    }
                    if (consistent || beatStreak_ >= 4u) {
                        musicConfirmed_ = true;
                    }
                }
                prevBeatIntervalMs_ = dt;
            } else {
                beatStreak_ = 1u;
                prevBeatIntervalMs_ = 0u;
            }
        } else {
            beatStreak_ = 1u;
            prevBeatIntervalMs_ = 0u;
        }
        hasBeat_ = true;
        lastBeatMs_ = nowMs;
    }

    rollingAvg_ = std::max(kMinRollingRms, 0.92f * rollingAvg_ + 0.08f * rms);

    return {level, beat, musicConfirmed_};
}
