#include "ChimeDetector.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr uint32_t kLearnWindowMs = 4000u;
constexpr uint32_t kSilenceGapMs = 90u;
constexpr uint32_t kSustainWindowMs = 80u;
constexpr int kMaxPitchDriftHz = 125;
constexpr uint32_t kMinRepeatGapMs = 180u;
constexpr uint32_t kMaxRepeatGapMs = 2200u;
constexpr uint32_t kChimeHoldMs = 3000u;

float clampf(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

uint16_t binFreq(size_t idx) {
    return static_cast<uint16_t>(ChimeDetector::kMinFreqHz + idx * ChimeDetector::kStepFreqHz);
}

size_t nearestBin(uint16_t freqHz) {
    if (freqHz <= ChimeDetector::kMinFreqHz) return 0;
    if (freqHz >= ChimeDetector::kMaxFreqHz) return ChimeDetector::kNumBins - 1;
    return static_cast<size_t>((freqHz - ChimeDetector::kMinFreqHz + ChimeDetector::kStepFreqHz / 2u) /
                               ChimeDetector::kStepFreqHz);
}

}  // namespace

void ChimeDetector::startLearn(uint32_t nowMs) {
    learning_ = true;
    learnStartMs_ = nowMs;
    std::memset(learnVotes_, 0, sizeof(learnVotes_));
}

void ChimeDetector::cancelLearn() {
    learning_ = false;
}

float ChimeDetector::goertzelMagSq(const uint16_t* samples,
                                   size_t count,
                                   float mean,
                                   float freqHz,
                                   float sampleRateHz) {
    const float omega = kTwoPi * freqHz / sampleRateHz;
    const float coeff = 2.0f * std::cos(omega);
    float q1 = 0.0f;
    float q2 = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        const float x = static_cast<float>(samples[i]) - mean;
        const float q0 = coeff * q1 - q2 + x;
        q2 = q1;
        q1 = q0;
    }
    return q1 * q1 + q2 * q2 - q1 * q2 * coeff;
}

ChimeResult ChimeDetector::processBlock(const uint16_t* samples,
                                        size_t count,
                                        float sampleRateHz,
                                        uint16_t targetFreqHz,
                                        float sensitivity,
                                        uint32_t nowMs) {
    ChimeResult res{};

    if (chimeActive_ && static_cast<uint32_t>(nowMs - lastChimeMs_) >= kChimeHoldMs) {
        chimeActive_ = false;
    }

    const float sens = clampf(sensitivity, 0.2f, 3.0f, 1.0f);
    const float minP2P = std::max(55.0f, 110.0f / sens);

    bool toneMatched = false;
    size_t matchedBin = 0;
    uint16_t matchedFreqHz = 0;

    if (samples != nullptr && count >= 32u && sampleRateHz >= 4000.0f) {
        uint16_t minVal = samples[0];
        uint16_t maxVal = samples[0];
        double sum = 0.0;
        for (size_t i = 0; i < count; ++i) {
            const uint16_t s = samples[i];
            if (s < minVal) minVal = s;
            if (s > maxVal) maxVal = s;
            sum += static_cast<double>(s);
        }

        const float peakToPeak = static_cast<float>(maxVal - minVal);
        const float mean = static_cast<float>(sum / static_cast<double>(count));

        double totalEnergy = 0.0;
        for (size_t i = 0; i < count; ++i) {
            const float diff = static_cast<float>(samples[i]) - mean;
            totalEnergy += static_cast<double>(diff) * static_cast<double>(diff);
        }

        if (peakToPeak >= minP2P && totalEnergy >= 1.0) {
            float ratios[kNumBins]{};
            const float maxAllowedFreq = sampleRateHz * 0.45f;
            const float normFactor = 2.0f / (static_cast<float>(count) * static_cast<float>(totalEnergy));

            size_t bestIdx = 0;
            float bestRatio = -1.0f;
            for (size_t k = 0; k < kNumBins; ++k) {
                const float f = static_cast<float>(binFreq(k));
                if (f >= maxAllowedFreq) {
                    continue;
                }
                const float magSq = goertzelMagSq(samples, count, mean, f, sampleRateHz);
                const float r = magSq * normFactor;
                ratios[k] = r;
                if (r > bestRatio) {
                    bestRatio = r;
                    bestIdx = k;
                }
            }

            const bool useTarget = (!learning_ && targetFreqHz >= kMinFreqHz && targetFreqHz <= kMaxFreqHz);
            const size_t checkIdx = useTarget ? nearestBin(targetFreqHz) : bestIdx;
            const float peakRatio = ratios[checkIdx];
            const float leftRatio = (checkIdx > 0) ? ratios[checkIdx - 1] : 0.0f;
            const float rightRatio = (checkIdx + 1 < kNumBins) ? ratios[checkIdx + 1] : 0.0f;
            const float pairRatio = peakRatio + std::max(leftRatio, rightRatio);
            const float bandRatio = peakRatio + leftRatio + rightRatio;

            if (useTarget) {
                toneMatched = (peakRatio >= 0.30f && pairRatio >= 0.55f && bandRatio >= 0.62f);
            } else {
                toneMatched = (peakRatio >= 0.36f && pairRatio >= 0.65f && bandRatio >= 0.72f);
            }

            if (toneMatched) {
                matchedBin = checkIdx;
                matchedFreqHz = binFreq(checkIdx);
            }
        }
    }

    if (learning_) {
        bool finishLearn = (static_cast<int32_t>(nowMs - learnStartMs_) >= static_cast<int32_t>(kLearnWindowMs));
        if (toneMatched) {
            if (learnVotes_[matchedBin] < 255u) {
                ++learnVotes_[matchedBin];
            }
            if (learnVotes_[matchedBin] >= 6u) {
                finishLearn = true;
            }
        }

        if (finishLearn) {
            learning_ = false;
            size_t winIdx = 0;
            uint8_t winVotes = 0;
            for (size_t k = 0; k < kNumBins; ++k) {
                if (learnVotes_[k] > winVotes) {
                    winVotes = learnVotes_[k];
                    winIdx = k;
                }
            }
            if (winVotes >= 2u) {
                res.learnCompleted = true;
                res.learnedFreqHz = binFreq(winIdx);
            }
        }
        res.learning = learning_;
        res.chimeActive = chimeActive_;
        res.detectedFreqHz = chimeActive_ ? activeFreqHz_ : 0u;
        return res;
    }

    if (toneMatched) {
        const bool continuesDing =
            hasTone_ &&
            (static_cast<uint32_t>(nowMs - lastToneMs_) <= kSustainWindowMs) &&
            (std::abs(static_cast<int>(matchedFreqHz) - static_cast<int>(sustainFreqHz_)) <= kMaxPitchDriftHz);
        if (continuesDing) {
            if (sustainedBlocks_ < 255u) {
                ++sustainedBlocks_;
            }
        } else {
            sustainedBlocks_ = 1u;
            sustainFreqHz_ = matchedFreqHz;
            currentDingCounted_ = false;
        }
        hasTone_ = true;
        lastToneMs_ = nowMs;

        if (!currentDingCounted_ && sustainedBlocks_ >= 2u) {
            currentDingCounted_ = true;
            const bool useTarget = (targetFreqHz >= kMinFreqHz && targetFreqHz <= kMaxFreqHz);
            if (hasOnset_) {
                const uint32_t dt = static_cast<uint32_t>(nowMs - lastOnsetMs_);
                const int diffHz = std::abs(static_cast<int>(matchedFreqHz) - static_cast<int>(lastOnsetFreqHz_));
                if (dt >= kMinRepeatGapMs && dt <= kMaxRepeatGapMs && diffHz <= kMaxPitchDriftHz) {
                    if (onsetStreak_ < 255u) {
                        ++onsetStreak_;
                    }
                    const uint8_t requiredDings = useTarget ? 2u : 3u;
                    if (onsetStreak_ >= requiredDings) {
                        chimeActive_ = true;
                        lastChimeMs_ = nowMs;
                        activeFreqHz_ = matchedFreqHz;
                    }
                } else if (dt > kMaxRepeatGapMs || diffHz > kMaxPitchDriftHz) {
                    onsetStreak_ = 1u;
                }
            } else {
                onsetStreak_ = 1u;
            }
            hasOnset_ = true;
            lastOnsetMs_ = nowMs;
            lastOnsetFreqHz_ = matchedFreqHz;
        } else if (currentDingCounted_ && chimeActive_) {
            // Refresh hold while a confirmed chime tone continues
            lastChimeMs_ = nowMs;
            activeFreqHz_ = matchedFreqHz;
        }
    } else if (hasTone_ && static_cast<uint32_t>(nowMs - lastToneMs_) >= kSilenceGapMs) {
        sustainedBlocks_ = 0u;
        currentDingCounted_ = false;
    }

    res.chimeActive = chimeActive_;
    res.detectedFreqHz = chimeActive_ ? activeFreqHz_ : 0u;
    res.learning = false;
    return res;
}
