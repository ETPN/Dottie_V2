#pragma once

#include <cstdint>

#include "BuzzerSequencer.h"
#include "ConfigModel.h"
#include "ObdTypes.h"
#include "SensorSnapshot.h"

enum class ReactionState : uint8_t {
    Idle = 0,
    Sleepy,
    HighSpeed,
    Dancing,
    HardCornerLeft,
    HardCornerRight,
    HardAccel,
    HardBrake,
    Surprised,
    Scared,
    ChimeParked,
    ChimeDriving,
    ObdAlert
};

enum class IdleMood : uint8_t {
    Happy = 0,
    Chill,
    Curious,
    Mischievous,
    Sleepy
};

struct FacePose {
    float eyeOffsetX = 0.0f;
    float eyeOffsetY = 0.0f;
    float eyeScaleX = 1.0f;
    float eyeScaleY = 1.0f;
    float lidTop = 0.0f;
    float lidBottom = 0.0f;
    float lidTilt = 0.0f;
    float bounceY = 0.0f;
    float hudIntensity = 0.25f;
    bool blinking = false;
};

struct PersonalityOutput {
    ReactionState state = ReactionState::Idle;
    IdleMood mood = IdleMood::Happy;
    FacePose pose{};
    SoundEvent sound = SoundEvent::None;
    uint8_t danceVariant = 0;
};

class PersonalityEngine {
public:
    PersonalityOutput update(const SensorSnapshot& snap, const DottieConfig& cfg, uint32_t nowMs);
    PersonalityOutput update(const SensorSnapshot& snap, const ObdSnapshot& obd,
                             const DottieConfig& cfg, uint32_t nowMs);
    void resetReactionHold();

private:
    static uint8_t highGPriority(ReactionState state);
    static bool isHighGState(ReactionState state);

    FacePose computeTargetPose(ReactionState state, IdleMood mood, const SensorSnapshot& snap,
                               uint32_t nowMs, bool blinking) const;
    void updateBlink(ReactionState state, uint32_t nowMs);
    void updateGlance(uint32_t nowMs);

    bool initialized_ = false;
    uint32_t lastUpdateMs_ = 0;

    bool holdActive_ = false;
    ReactionState heldState_ = ReactionState::Idle;
    uint32_t holdStartMs_ = 0;
    float heldLatG_ = 0.0f;

    bool hasBrakeSound_ = false;
    uint32_t lastBrakeSoundMs_ = 0;
    bool hasAccelSound_ = false;
    uint32_t lastAccelSoundMs_ = 0;
    bool surprisedHoldActive_ = false;
    uint32_t surprisedHoldStartMs_ = 0;
    bool hasSurprisedSound_ = false;
    uint32_t lastSurprisedSoundMs_ = 0;
    bool chimeHoldActive_ = false;
    ReactionState chimeHoldState_ = ReactionState::ChimeParked;
    uint32_t chimeHoldStartMs_ = 0;

    uint32_t stationarySinceMs_ = 0;
    bool sleepyLatched_ = false;
    bool resetStationaryPending_ = false;
    uint32_t moodStartMs_ = 0;

    bool blinking_ = false;
    uint32_t blinkStartMs_ = 0;
    uint32_t lastBlinkMs_ = 0;
    uint32_t nextBlinkIntervalMs_ = 3800u;
    uint32_t blinkCount_ = 0;

    uint32_t glanceStartMs_ = 0;
    uint32_t glanceStep_ = 0;
    float glanceX_ = 0.0f;
    float glanceY_ = 0.0f;

    uint32_t lastBeatMs_ = 0;
    bool hasBeat_ = false;

    bool wasDancing_ = false;
    uint8_t activeDanceVariant_ = 0;
    uint32_t danceRollCount_ = 0;
    uint8_t lastSimDanceSeq_ = 0;

    FacePose pose_{};
};
