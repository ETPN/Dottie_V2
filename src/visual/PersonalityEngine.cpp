#include "PersonalityEngine.h"

#include <cmath>

namespace {

constexpr uint32_t kReactionHoldMs = 900u;
constexpr uint32_t kChimeHoldMs = 2600u;
constexpr uint32_t kSoundCooldownMs = 1500u;
constexpr uint32_t kSleepyIdleMs = 120000u;
constexpr uint32_t kMoodRotateMs = 1800000u;
constexpr uint32_t kBlinkDurationMs = 140u;
constexpr uint32_t kGlanceIntervalMs = 4200u;
constexpr float kTwoPi = 6.28318530717958647692f;

float finiteOrZero(float v) {
    return std::isfinite(v) ? v : 0.0f;
}

float positiveOr(float v, float fallback) {
    return (std::isfinite(v) && v > 0.0f) ? v : fallback;
}

float clampf(float v, float lo, float hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

float lerpf(float current, float target, float alpha) {
    return current + (target - current) * alpha;
}

bool isOppositeCorner(ReactionState current, ReactionState incoming) {
    return (current == ReactionState::HardCornerRight && incoming == ReactionState::HardCornerLeft) ||
           (current == ReactionState::HardCornerLeft && incoming == ReactionState::HardCornerRight);
}

}  // namespace

uint8_t PersonalityEngine::highGPriority(ReactionState state) {
    switch (state) {
        case ReactionState::Scared:
            return 4u;
        case ReactionState::HardBrake:
            return 3u;
        case ReactionState::HardAccel:
            return 2u;
        case ReactionState::HardCornerLeft:
        case ReactionState::HardCornerRight:
            return 1u;
        default:
            return 0u;
    }
}

bool PersonalityEngine::isHighGState(ReactionState state) {
    return highGPriority(state) > 0u;
}

void PersonalityEngine::updateBlink(ReactionState state, uint32_t nowMs) {
    if (isHighGState(state) || state == ReactionState::Surprised || state == ReactionState::ChimeDriving) {
        blinking_ = false;
        return;
    }

    if (blinking_) {
        if (static_cast<uint32_t>(nowMs - blinkStartMs_) >= kBlinkDurationMs) {
            blinking_ = false;
            lastBlinkMs_ = nowMs;
            ++blinkCount_;
            nextBlinkIntervalMs_ = 3200u + ((blinkCount_ * 733u) % 2400u);
        }
        return;
    }

    if (static_cast<uint32_t>(nowMs - lastBlinkMs_) >= nextBlinkIntervalMs_) {
        blinking_ = true;
        blinkStartMs_ = nowMs;
    }
}

void PersonalityEngine::updateGlance(uint32_t nowMs) {
    static constexpr float kGlanceTableX[6] = {0.0f, 0.25f, -0.22f, 0.15f, 0.0f, -0.28f};
    static constexpr float kGlanceTableY[6] = {0.0f, -0.08f, 0.05f, 0.10f, -0.06f, 0.0f};

    if (static_cast<uint32_t>(nowMs - glanceStartMs_) >= kGlanceIntervalMs) {
        glanceStartMs_ = nowMs;
        glanceStep_ = (glanceStep_ + 1u) % 6u;
        glanceX_ = kGlanceTableX[glanceStep_];
        glanceY_ = kGlanceTableY[glanceStep_];
    }
}

FacePose PersonalityEngine::computeTargetPose(ReactionState state, IdleMood mood, const SensorSnapshot& snap,
                                              uint32_t nowMs, bool blinking) const {
    FacePose target{};
    target.blinking = blinking;

    switch (state) {
        case ReactionState::Scared:
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = -0.05f;
            target.eyeScaleX = 1.18f;
            target.eyeScaleY = 1.24f;
            target.lidTop = 0.0f;
            target.lidBottom = 0.0f;
            target.lidTilt = -0.45f;
            target.bounceY = 0.0f;
            target.hudIntensity = 1.0f;
            break;

        case ReactionState::Surprised:
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = -0.08f;
            target.eyeScaleX = 1.10f;
            target.eyeScaleY = 1.28f;
            target.lidTop = 0.0f;
            target.lidBottom = 0.0f;
            target.lidTilt = -0.15f;
            target.bounceY = -0.12f;
            target.hudIntensity = 0.85f;
            break;

        case ReactionState::ChimeParked: {
            const float sway = std::sin(static_cast<float>(nowMs % 900u) / 900.0f * kTwoPi);
            target.eyeOffsetX = 0.14f;
            target.eyeOffsetY = -0.06f;
            target.eyeScaleX = 1.06f;
            target.eyeScaleY = 1.12f;
            target.lidTop = 0.0f;
            target.lidBottom = 0.08f;
            target.lidTilt = 0.18f;
            target.bounceY = -0.08f * std::fabs(sway);
            target.hudIntensity = 0.70f;
            break;
        }

        case ReactionState::ChimeDriving:
        case ReactionState::ObdAlert:
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = 0.16f;
            target.eyeScaleX = 1.04f;
            target.eyeScaleY = 1.08f;
            target.lidTop = 0.12f;
            target.lidBottom = 0.05f;
            target.lidTilt = -0.35f;
            target.bounceY = 0.0f;
            target.hudIntensity = 0.90f;
            break;

        case ReactionState::HardBrake:
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = 0.22f;
            target.eyeScaleX = 0.88f;
            target.eyeScaleY = 1.20f;
            target.lidTop = 0.24f;
            target.lidBottom = 0.0f;
            target.lidTilt = 0.55f;
            target.bounceY = 0.12f;
            target.hudIntensity = 1.0f;
            break;

        case ReactionState::HardAccel:
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = -0.16f;
            target.eyeScaleX = 1.12f;
            target.eyeScaleY = 1.16f;
            target.lidTop = 0.16f;
            target.lidBottom = 0.0f;
            target.lidTilt = 0.38f;
            target.bounceY = -0.10f;
            target.hudIntensity = 0.95f;
            break;

        case ReactionState::HardCornerRight:
        case ReactionState::HardCornerLeft: {
            const float activeLatG = std::fabs(finiteOrZero(snap.latG)) > 0.1f ? finiteOrZero(snap.latG) : heldLatG_;
            const float mag = clampf(std::fabs(activeLatG) / 1.1f, 0.35f, 1.0f);
            const float dir = (state == ReactionState::HardCornerRight) ? 1.0f : -1.0f;
            target.eyeOffsetX = dir * mag;
            target.eyeOffsetY = 0.04f;
            target.eyeScaleX = 0.95f;
            target.eyeScaleY = 1.05f;
            target.lidTop = 0.14f;
            target.lidBottom = 0.0f;
            target.lidTilt = 0.28f;
            target.bounceY = 0.0f;
            target.hudIntensity = 0.85f;
            break;
        }

        case ReactionState::Dancing: {
            const float phase = static_cast<float>(nowMs % 480u) / 480.0f;
            const float sway = std::sin(phase * kTwoPi);
            float beatPop = 0.0f;
            if (hasBeat_) {
                const uint32_t sinceBeat = static_cast<uint32_t>(nowMs - lastBeatMs_);
                if (sinceBeat < 220u) {
                    const float u = 1.0f - (static_cast<float>(sinceBeat) / 220.0f);
                    beatPop = u * u;
                }
            }
            if (activeDanceVariant_ == 1u) {
                // Dance 2: Head-Bob Groove (wide sway, playful tilt, double-tempo bounce)
                target.eyeOffsetX = sway * 0.52f;
                target.eyeOffsetY = -0.04f * beatPop;
                target.eyeScaleX = 1.02f + 0.06f * beatPop;
                target.eyeScaleY = 1.04f + 0.08f * beatPop;
                target.lidTop = 0.0f;
                target.lidBottom = 0.24f;
                target.lidTilt = 0.24f * sway;
                target.bounceY = -0.28f * beatPop + 0.16f * std::cos(phase * kTwoPi * 2.0f);
                target.hudIntensity = 0.65f + 0.35f * beatPop;
            } else if (activeDanceVariant_ == 2u) {
                // Dance 3: Beat-Pop Rave (fast double-time bounce, wide excited eyes)
                const float phase2 = static_cast<float>(nowMs % 280u) / 280.0f;
                target.eyeOffsetX = std::sin(phase2 * kTwoPi) * 0.18f;
                target.eyeOffsetY = -0.06f * beatPop;
                target.eyeScaleX = 1.12f + 0.08f * beatPop;
                target.eyeScaleY = 1.15f + 0.10f * beatPop;
                target.lidTop = 0.0f;
                target.lidBottom = 0.10f;
                target.lidTilt = 0.0f;
                target.bounceY = -0.42f * beatPop - 0.20f * std::fabs(std::sin(phase2 * kTwoPi));
                target.hudIntensity = 0.85f + 0.15f * beatPop;
            } else {
                // Dance 1: 5-Bar Equalizer + happy bounce
                target.eyeOffsetX = sway * 0.14f;
                target.eyeOffsetY = -0.05f * beatPop;
                target.eyeScaleX = 1.05f + 0.08f * beatPop;
                target.eyeScaleY = 1.02f + 0.10f * beatPop;
                target.lidTop = 0.0f;
                target.lidBottom = 0.36f;
                target.lidTilt = 0.08f * sway;
                target.bounceY = -0.38f * beatPop - 0.18f * std::fabs(std::sin(phase * kTwoPi));
                target.hudIntensity = 0.65f + 0.35f * beatPop;
            }
            break;
        }

        case ReactionState::HighSpeed:
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = -0.04f;
            target.eyeScaleX = 1.08f;
            target.eyeScaleY = 0.82f;
            target.lidTop = 0.22f;
            target.lidBottom = 0.12f;
            target.lidTilt = 0.35f;
            target.bounceY = 0.0f;
            target.hudIntensity = 0.80f;
            break;

        case ReactionState::Sleepy: {
            const float breathPhase = static_cast<float>(nowMs % 4000u) / 4000.0f;
            target.eyeOffsetX = 0.0f;
            target.eyeOffsetY = 0.12f;
            target.eyeScaleX = 1.0f;
            target.eyeScaleY = 0.74f;
            target.lidTop = 0.65f;
            target.lidBottom = 0.10f;
            target.lidTilt = -0.25f;
            target.bounceY = 0.06f * std::sin(breathPhase * kTwoPi);
            target.hudIntensity = 0.10f;
            break;
        }

        case ReactionState::Idle:
        default:
            if (snap.simBored) {
                const float boredPhase = static_cast<float>(nowMs % 3200u) / 3200.0f;
                target.eyeOffsetX = std::sin(boredPhase * kTwoPi) * 0.44f;
                target.eyeOffsetY = -0.06f * std::cos(boredPhase * kTwoPi);
                target.eyeScaleX = 1.0f;
                target.eyeScaleY = 0.88f;
                target.lidTop = 0.34f;
                target.lidBottom = 0.04f;
                target.lidTilt = -0.08f;
                target.hudIntensity = 0.18f;
                break;
            }
            target.eyeOffsetX = glanceX_;
            target.eyeOffsetY = glanceY_;
            switch (mood) {
                case IdleMood::Happy:
                    target.eyeScaleX = 1.0f;
                    target.eyeScaleY = 1.0f;
                    target.lidTop = 0.0f;
                    target.lidBottom = 0.15f;
                    target.lidTilt = 0.0f;
                    target.hudIntensity = 0.35f;
                    break;
                case IdleMood::Chill:
                    target.eyeScaleX = 1.0f;
                    target.eyeScaleY = 0.92f;
                    target.lidTop = 0.20f;
                    target.lidBottom = 0.05f;
                    target.lidTilt = 0.0f;
                    target.hudIntensity = 0.25f;
                    break;
                case IdleMood::Curious:
                    target.eyeScaleX = 1.05f;
                    target.eyeScaleY = 1.08f;
                    target.lidTop = 0.0f;
                    target.lidBottom = 0.0f;
                    target.lidTilt = 0.15f;
                    target.hudIntensity = 0.40f;
                    break;
                case IdleMood::Mischievous:
                    target.eyeScaleX = 1.05f;
                    target.eyeScaleY = 0.95f;
                    target.lidTop = 0.12f;
                    target.lidBottom = 0.10f;
                    target.lidTilt = 0.35f;
                    target.hudIntensity = 0.45f;
                    break;
                case IdleMood::Sleepy:
                    target.eyeScaleX = 1.0f;
                    target.eyeScaleY = 0.85f;
                    target.lidTop = 0.45f;
                    target.lidBottom = 0.05f;
                    target.lidTilt = -0.15f;
                    target.hudIntensity = 0.15f;
                    break;
            }
            break;
    }

    if (blinking) {
        target.lidTop = 0.95f;
        target.lidBottom = 0.15f;
    }

    return target;
}

void PersonalityEngine::resetReactionHold() {
    holdActive_ = false;
    heldState_ = ReactionState::Idle;
    holdStartMs_ = 0u;
    surprisedHoldActive_ = false;
    surprisedHoldStartMs_ = 0u;
    chimeHoldActive_ = false;
    chimeHoldStartMs_ = 0u;
    sleepyLatched_ = false;
    resetStationaryPending_ = true;
}

PersonalityOutput PersonalityEngine::update(const SensorSnapshot& snap, const DottieConfig& cfg, uint32_t nowMs) {
    return update(snap, ObdSnapshot{}, cfg, nowMs);
}

PersonalityOutput PersonalityEngine::update(const SensorSnapshot& snap, const ObdSnapshot& obd,
                                            const DottieConfig& cfg, uint32_t nowMs) {
    float dtSec = 0.05f;
    if (!initialized_) {
        initialized_ = true;
        lastUpdateMs_ = nowMs;
        stationarySinceMs_ = nowMs;
        moodStartMs_ = nowMs;
        lastBlinkMs_ = nowMs;
        glanceStartMs_ = nowMs;
    } else {
        const uint32_t dtMs = static_cast<uint32_t>(nowMs - lastUpdateMs_);
        dtSec = clampf(static_cast<float>(dtMs) * 0.001f, 0.0f, 0.25f);
        lastUpdateMs_ = nowMs;
    }
    if (resetStationaryPending_) {
        stationarySinceMs_ = nowMs;
        resetStationaryPending_ = false;
    }

    const float lonG = finiteOrZero(snap.lonG);
    const float latG = finiteOrZero(snap.latG);
    const bool hasObdSpeed = obd.linkAlive && obd.hasSpd && std::isfinite(obd.speedKmh);
    const float speedKmh = hasObdSpeed ? obd.speedKmh : finiteOrZero(snap.speedKmh);
    const bool speedValid = snap.gpsFix || hasObdSpeed;
    const bool obdOverheat = obd.linkAlive && obd.hasClt && std::isfinite(obd.coolantC) && (obd.coolantC >= 105.0f);

    if (snap.beatDetected) {
        hasBeat_ = true;
        lastBeatMs_ = nowMs;
    }

    const float brakeThresh = positiveOr(cfg.brakeThresholdG, 0.45f);
    const float accelThresh = positiveOr(cfg.accelThresholdG, 0.40f);
    const float cornerThresh = positiveOr(cfg.cornerThresholdG, 0.45f);
    const float highwayThresh = positiveOr(cfg.highwayThresholdKmh, 96.5f);

    ReactionState instantHighG = ReactionState::Idle;
    if (lonG <= -(brakeThresh * 1.8f)) {
        instantHighG = ReactionState::Scared;
    } else if (lonG <= -brakeThresh) {
        instantHighG = ReactionState::HardBrake;
    } else if (lonG >= accelThresh) {
        instantHighG = ReactionState::HardAccel;
    } else if (latG >= cornerThresh) {
        instantHighG = ReactionState::HardCornerRight;
    } else if (latG <= -cornerThresh) {
        instantHighG = ReactionState::HardCornerLeft;
    }

    ReactionState activeState = ReactionState::Idle;
    SoundEvent emittedSound = SoundEvent::None;
    const ReactionState prevHeld = heldState_;
    const bool wasHolding = holdActive_;

    if (holdActive_) {
        const uint8_t heldRank = highGPriority(heldState_);
        const uint8_t incomingRank = highGPriority(instantHighG);
        if (incomingRank > heldRank || isOppositeCorner(heldState_, instantHighG) || instantHighG == heldState_) {
            heldState_ = instantHighG;
            holdStartMs_ = nowMs;
        } else if (static_cast<uint32_t>(nowMs - holdStartMs_) >= kReactionHoldMs) {
            if (isHighGState(instantHighG)) {
                heldState_ = instantHighG;
                holdStartMs_ = nowMs;
            } else {
                holdActive_ = false;
                heldState_ = ReactionState::Idle;
            }
        }
    } else if (isHighGState(instantHighG)) {
        holdActive_ = true;
        heldState_ = instantHighG;
        holdStartMs_ = nowMs;
    }

    if (holdActive_ &&
        (instantHighG == ReactionState::HardCornerRight || instantHighG == ReactionState::HardCornerLeft) &&
        heldState_ == instantHighG) {
        heldLatG_ = latG;
    }

    const bool enteredNewHighG = holdActive_ && (!wasHolding || heldState_ != prevHeld);
    if (enteredNewHighG) {
        if (heldState_ == ReactionState::HardBrake || heldState_ == ReactionState::Scared) {
            if (!hasBrakeSound_ || static_cast<uint32_t>(nowMs - lastBrakeSoundMs_) >= kSoundCooldownMs) {
                emittedSound = SoundEvent::HardBrake;
                hasBrakeSound_ = true;
                lastBrakeSoundMs_ = nowMs;
            }
        } else if (heldState_ == ReactionState::HardAccel) {
            if (!hasAccelSound_ || static_cast<uint32_t>(nowMs - lastAccelSoundMs_) >= kSoundCooldownMs) {
                emittedSound = SoundEvent::HardAccel;
                hasAccelSound_ = true;
                lastAccelSoundMs_ = nowMs;
            }
        }
    }

    const float micLevel = finiteOrZero(snap.micLevel);
    const bool chimeTrigger = (cfg.chimeEnabled && snap.chimeActive);
    const bool instantSurprised = (micLevel >= 0.85f && !snap.musicActive && !chimeTrigger);
    const bool wasSurprised = surprisedHoldActive_;
    if (surprisedHoldActive_) {
        if (instantSurprised) {
            surprisedHoldStartMs_ = nowMs;
        } else if (static_cast<uint32_t>(nowMs - surprisedHoldStartMs_) >= kReactionHoldMs) {
            surprisedHoldActive_ = false;
        }
    } else if (instantSurprised) {
        surprisedHoldActive_ = true;
        surprisedHoldStartMs_ = nowMs;
    }

    if (!holdActive_ && surprisedHoldActive_ && !wasSurprised && emittedSound == SoundEvent::None) {
        if (!hasSurprisedSound_ || static_cast<uint32_t>(nowMs - lastSurprisedSoundMs_) >= kSoundCooldownMs) {
            emittedSound = SoundEvent::ModeClick;
            hasSurprisedSound_ = true;
            lastSurprisedSoundMs_ = nowMs;
        }
    }

    const bool chimeDriving = (speedValid && speedKmh >= 8.0f);
    if (chimeTrigger) {
        surprisedHoldActive_ = false;
        chimeHoldActive_ = true;
        chimeHoldState_ = chimeDriving ? ReactionState::ChimeDriving : ReactionState::ChimeParked;
        chimeHoldStartMs_ = nowMs;
    } else if (chimeHoldActive_ && static_cast<uint32_t>(nowMs - chimeHoldStartMs_) >= kChimeHoldMs) {
        chimeHoldActive_ = false;
    }

    const bool isMoving = speedValid && speedKmh >= 2.0f;
    const bool isDancing = cfg.danceEnabled && snap.musicActive;
    if (holdActive_ || surprisedHoldActive_ || chimeHoldActive_ || obdOverheat || isMoving || isDancing) {
        stationarySinceMs_ = nowMs;
        sleepyLatched_ = false;
    } else if (static_cast<uint32_t>(nowMs - stationarySinceMs_) >= kSleepyIdleMs) {
        sleepyLatched_ = true;
    }

    if (holdActive_) {
        activeState = heldState_;
    } else if (obdOverheat) {
        activeState = ReactionState::ObdAlert;
    } else if (chimeHoldActive_) {
        activeState = chimeHoldState_;
    } else if (surprisedHoldActive_) {
        activeState = ReactionState::Surprised;
    } else if (isDancing) {
        activeState = ReactionState::Dancing;
    } else if (speedValid && speedKmh >= highwayThresh) {
        activeState = ReactionState::HighSpeed;
    } else if (sleepyLatched_ || snap.simTired) {
        activeState = ReactionState::Sleepy;
    } else {
        activeState = ReactionState::Idle;
    }

    if (activeState == ReactionState::Dancing) {
        if (cfg.danceStyle != DanceStyle::Random) {
            activeDanceVariant_ = static_cast<uint8_t>(cfg.danceStyle) % 3u;
        } else if (!wasDancing_ || (snap.simDanceSeq != lastSimDanceSeq_)) {
            ++danceRollCount_;
            uint8_t rolled = static_cast<uint8_t>((nowMs ^ (danceRollCount_ * 2654435761u)) % 3u);
            if (rolled == activeDanceVariant_) {
                rolled = static_cast<uint8_t>((rolled + 1u) % 3u);
            }
            activeDanceVariant_ = rolled;
        }
    }
    wasDancing_ = (activeState == ReactionState::Dancing);
    lastSimDanceSeq_ = snap.simDanceSeq;

    const uint32_t moodElapsed = static_cast<uint32_t>(nowMs - moodStartMs_);
    IdleMood mood = static_cast<IdleMood>((moodElapsed / kMoodRotateMs) % 5u);
    if (snap.simBored && activeState == ReactionState::Idle) {
        mood = IdleMood::Chill;
    }

    updateBlink(activeState, nowMs);
    updateGlance(nowMs);

    const FacePose target = computeTargetPose(activeState, mood, snap, nowMs, blinking_);
    const float rate = isHighGState(activeState) ? 16.0f : (blinking_ ? 24.0f : (activeState == ReactionState::Dancing ? 13.0f : 9.0f));
    const float alpha = 1.0f - std::exp(-rate * dtSec);

    pose_.eyeOffsetX = lerpf(pose_.eyeOffsetX, target.eyeOffsetX, alpha);
    pose_.eyeOffsetY = lerpf(pose_.eyeOffsetY, target.eyeOffsetY, alpha);
    pose_.eyeScaleX = lerpf(pose_.eyeScaleX, target.eyeScaleX, alpha);
    pose_.eyeScaleY = lerpf(pose_.eyeScaleY, target.eyeScaleY, alpha);
    pose_.lidTop = lerpf(pose_.lidTop, target.lidTop, alpha);
    pose_.lidBottom = lerpf(pose_.lidBottom, target.lidBottom, alpha);
    pose_.lidTilt = lerpf(pose_.lidTilt, target.lidTilt, alpha);
    pose_.bounceY = lerpf(pose_.bounceY, target.bounceY, alpha);
    pose_.hudIntensity = lerpf(pose_.hudIntensity, target.hudIntensity, alpha);
    pose_.blinking = target.blinking;

    PersonalityOutput out{};
    out.state = activeState;
    out.mood = mood;
    out.pose = pose_;
    out.sound = emittedSound;
    out.danceVariant = activeDanceVariant_;
    return out;
}
