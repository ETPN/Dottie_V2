#pragma once

#include <cstdint>

#include "SensorSnapshot.h"

class SimulatorOverride {
public:
    void triggerBrake(uint32_t nowMs, uint32_t durationMs = 2000, float brakeG = -0.8f);
    void triggerAccel(uint32_t nowMs, uint32_t durationMs = 2000, float accelG = 0.7f);
    void triggerCorner(float latG, uint32_t nowMs, uint32_t durationMs = 2000);
    void triggerScared(uint32_t nowMs, uint32_t durationMs = 2500, float scaredG = -1.15f);
    void triggerSurprised(uint32_t nowMs, uint32_t durationMs = 2200);
    void triggerChime(uint32_t nowMs, uint32_t durationMs = 2800);
    void triggerDance(uint32_t nowMs, uint32_t durationMs = 6000);
    void triggerBored(uint32_t nowMs, uint32_t durationMs = 6000);
    void triggerTired(uint32_t nowMs, uint32_t durationMs = 6000);
    void setSpeedKmh(float kmh, uint32_t nowMs, uint32_t durationMs = 10000);
    void clearReactions();
    void clear();
    void apply(SensorSnapshot& snap, uint32_t nowMs) const;

private:
    enum class GMode : uint8_t {
        None = 0,
        Brake,
        Accel,
        Corner,
        Scared
    };

    GMode gMode_ = GMode::None;
    float lonGValue_ = 0.0f;
    float cornerLatG_ = 0.0f;
    uint32_t gStartMs_ = 0;
    uint32_t gDurationMs_ = 0;

    bool danceActive_ = false;
    uint32_t danceStartMs_ = 0;
    uint32_t danceDurationMs_ = 0;
    uint8_t danceSeq_ = 0;

    bool speedActive_ = false;
    float speedKmh_ = 0.0f;
    uint32_t speedStartMs_ = 0;
    uint32_t speedDurationMs_ = 0;

    bool surprisedActive_ = false;
    uint32_t surprisedStartMs_ = 0;
    uint32_t surprisedDurationMs_ = 0;

    bool chimeActive_ = false;
    uint32_t chimeStartMs_ = 0;
    uint32_t chimeDurationMs_ = 0;

    bool boredActive_ = false;
    uint32_t boredStartMs_ = 0;
    uint32_t boredDurationMs_ = 0;

    bool tiredActive_ = false;
    uint32_t tiredStartMs_ = 0;
    uint32_t tiredDurationMs_ = 0;
};
