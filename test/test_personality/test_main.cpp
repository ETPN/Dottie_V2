#include <unity.h>

#include <cmath>
#include <cstdint>
#include <limits>

#include "ConfigModel.h"
#include "ObdTypes.h"
#include "PersonalityEngine.h"
#include "SensorSnapshot.h"

void setUp() {}
void tearDown() {}

void test_priority_brake_overrides_dance_and_holds_without_flicker() {
    PersonalityEngine engine;
    DottieConfig cfg = makeDefaultConfig();
    SensorSnapshot snap{};
    snap.musicActive = true;
    snap.beatDetected = true;

    PersonalityOutput out = engine.update(snap, cfg, 1000);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Dancing), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::None), static_cast<uint8_t>(out.sound));

    // Inject hard braking while dancing -> HardBrake overrides and emits sound
    snap.lonG = -0.7f;
    out = engine.update(snap, cfg, 1050);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::HardBrake), static_cast<uint8_t>(out.sound));

    // Drop lonG back to 0.0f 200 ms later -> must hold HardBrake without jitter flicker
    snap.lonG = 0.0f;
    out = engine.update(snap, cfg, 1250);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::None), static_cast<uint8_t>(out.sound));

    // Still within >=800 ms hold window (at +800 ms from trigger)
    out = engine.update(snap, cfg, 1850);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(out.state));

    // After 900 ms hold expires -> returns cleanly to Dancing
    out = engine.update(snap, cfg, 2000);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Dancing), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::None), static_cast<uint8_t>(out.sound));

    // Re-trigger within 1500 ms cooldown -> state changes, sound suppressed
    snap.lonG = -0.7f;
    out = engine.update(snap, cfg, 2100);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::None), static_cast<uint8_t>(out.sound));

    // Let hold expire, wait past 1500 ms cooldown from 1050, then brake again -> sound chirps again
    snap.lonG = 0.0f;
    engine.update(snap, cfg, 3100);
    snap.lonG = -0.7f;
    out = engine.update(snap, cfg, 3200);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::HardBrake), static_cast<uint8_t>(out.sound));
}

void test_cornering_leans_eyes_proportionally() {
    DottieConfig cfg = makeDefaultConfig();

    {
        PersonalityEngine engine;
        SensorSnapshot snap{};
        snap.latG = 0.6f;

        PersonalityOutput out = engine.update(snap, cfg, 100);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardCornerRight), static_cast<uint8_t>(out.state));
        TEST_ASSERT_TRUE(out.pose.eyeOffsetX > 0.0f);
        TEST_ASSERT_TRUE(out.pose.lidTilt > 0.0f);

        // Settle right lean at +0.55g vs +0.95g to verify proportional magnitude
        snap.latG = 0.55f;
        for (uint32_t t = 150; t <= 600; t += 50) {
            out = engine.update(snap, cfg, t);
        }
        const float moderateOffset = out.pose.eyeOffsetX;

        snap.latG = 0.95f;
        for (uint32_t t = 650; t <= 1100; t += 50) {
            out = engine.update(snap, cfg, t);
        }
        TEST_ASSERT_TRUE(out.pose.eyeOffsetX > moderateOffset);
    }

    {
        PersonalityEngine engine;
        SensorSnapshot snap{};
        snap.latG = -0.6f;

        PersonalityOutput out = engine.update(snap, cfg, 100);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardCornerLeft), static_cast<uint8_t>(out.state));
        TEST_ASSERT_TRUE(out.pose.eyeOffsetX < 0.0f);
        TEST_ASSERT_TRUE(out.pose.lidTilt > 0.0f);
    }

    {
        PersonalityEngine engine;
        SensorSnapshot snap{};
        snap.lonG = -0.8f;
        PersonalityOutput brk = engine.update(snap, cfg, 100);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(brk.state));

        snap.lonG = 0.0f;
        engine.resetReactionHold();
        PersonalityOutput cleared = engine.update(snap, cfg, 150);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(cleared.state));
    }
}

void test_high_speed_and_prolonged_idle_sleepy() {
    DottieConfig cfg = makeDefaultConfig();

    {
        PersonalityEngine engine;
        SensorSnapshot snap{};
        snap.gpsFix = true;
        snap.speedKmh = 110.0f;

        PersonalityOutput out = engine.update(snap, cfg, 1000);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HighSpeed), static_cast<uint8_t>(out.state));
    }

    {
        PersonalityEngine engine;
        SensorSnapshot snap{};
        snap.gpsFix = true;
        snap.speedKmh = 0.0f;

        PersonalityOutput out = engine.update(snap, cfg, 1000);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(out.state));

        out = engine.update(snap, cfg, 60000);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(out.state));

        out = engine.update(snap, cfg, 125000);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Sleepy), static_cast<uint8_t>(out.state));

        // Moving again wakes from Sleepy back to Idle
        snap.speedKmh = 25.0f;
        out = engine.update(snap, cfg, 126000);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(out.state));
    }
}

void test_dance_config_and_priority_accel_over_corner() {
    PersonalityEngine engine;
    DottieConfig cfg = makeDefaultConfig();
    cfg.danceEnabled = false;

    SensorSnapshot snap{};
    snap.musicActive = true;
    snap.beatDetected = true;

    PersonalityOutput out = engine.update(snap, cfg, 100);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(out.state));

    // HardAccel overrides HardCorner even when both exceed thresholds
    snap.latG = 0.8f;
    snap.lonG = 0.6f;
    out = engine.update(snap, cfg, 200);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardAccel), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::HardAccel), static_cast<uint8_t>(out.sound));

    // HardBrake preempts HardAccel immediately even inside accel hold window
    snap.lonG = -0.7f;
    out = engine.update(snap, cfg, 300);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(out.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::HardBrake), static_cast<uint8_t>(out.sound));
}

void test_mood_rotation_blink_and_rollover() {
    PersonalityEngine engine;
    DottieConfig cfg = makeDefaultConfig();
    SensorSnapshot snap{};

    PersonalityOutput first = engine.update(snap, cfg, 1000);
    const IdleMood initialMood = first.mood;

    // 30 minutes later, mood should advance
    PersonalityOutput rotated = engine.update(snap, cfg, 1000u + 1800000u + 100u);
    TEST_ASSERT_TRUE(rotated.mood != initialMood);

    // Blink should occur at least once during a 7-second idle sweep at 50 ms steps
    bool sawBlink = false;
    bool sawNonBlink = false;
    for (uint32_t t = 2000000u; t <= 2007000u; t += 50u) {
        PersonalityOutput step = engine.update(snap, cfg, t);
        if (step.pose.blinking) {
            sawBlink = true;
        } else {
            sawNonBlink = true;
        }
    }
    TEST_ASSERT_TRUE(sawBlink);
    TEST_ASSERT_TRUE(sawNonBlink);

    // Unsigned uint32 rollover safety during reaction hold
    PersonalityEngine rolloverEngine;
    snap.lonG = -0.8f;
    PersonalityOutput brk = rolloverEngine.update(snap, cfg, 0xFFFFFF00u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(brk.state));

    snap.lonG = 0.0f;
    PersonalityOutput held = rolloverEngine.update(snap, cfg, 0x00000050u);  // +336 ms
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(held.state));

    PersonalityOutput released = rolloverEngine.update(snap, cfg, 0x00000300u);  // +1024 ms
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(released.state));
}

void test_scared_panic_stop_and_surprised_loud_noise() {
    DottieConfig cfg = makeDefaultConfig();
    PersonalityEngine engine;
    SensorSnapshot snap{};

    // Extreme panic braking triggers Scared (default brakeThresholdG = 0.45 -> >= 0.81g)
    snap.lonG = -0.95f;
    PersonalityOutput scared = engine.update(snap, cfg, 1000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Scared), static_cast<uint8_t>(scared.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::HardBrake), static_cast<uint8_t>(scared.sound));

    // Release after hold window
    snap.lonG = 0.0f;
    PersonalityOutput afterScared = engine.update(snap, cfg, 2000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(afterScared.state));

    // Sudden loud non-music noise triggers Surprised and holds 900 ms
    snap.micLevel = 0.92f;
    snap.musicActive = false;
    PersonalityOutput surp = engine.update(snap, cfg, 3000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Surprised), static_cast<uint8_t>(surp.state));

    snap.micLevel = 0.05f;
    PersonalityOutput surpHeld = engine.update(snap, cfg, 3300u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Surprised), static_cast<uint8_t>(surpHeld.state));

    PersonalityOutput surpReleased = engine.update(snap, cfg, 4000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(surpReleased.state));
}

void test_chime_parked_vs_driving_and_high_g_priority() {
    DottieConfig cfg = makeDefaultConfig();
    PersonalityEngine engine;
    SensorSnapshot snap{};

    // Parked chime (0 km/h) -> ChimeParked
    snap.chimeActive = true;
    snap.chimeFreqHz = 1000;
    snap.micLevel = 0.90f;  // chimeActive suppresses Surprised
    PersonalityOutput parked = engine.update(snap, cfg, 1000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::ChimeParked), static_cast<uint8_t>(parked.state));

    // Driving chime (gpsFix + 35 km/h) -> ChimeDriving
    snap.gpsFix = true;
    snap.speedKmh = 35.0f;
    PersonalityOutput driving = engine.update(snap, cfg, 1200u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::ChimeDriving), static_cast<uint8_t>(driving.state));

    // High-G HardBrake overrides ChimeDriving
    snap.lonG = -0.70f;
    PersonalityOutput brake = engine.update(snap, cfg, 1300u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(brake.state));

    // Disabled chime does not trigger ChimeParked
    PersonalityEngine engineOff;
    cfg.chimeEnabled = false;
    SensorSnapshot snapOff{};
    snapOff.chimeActive = true;
    PersonalityOutput offOut = engineOff.update(snapOff, cfg, 1000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(offOut.state));
}

void test_dance_style_variants_and_random_roll() {
    DottieConfig cfg = makeDefaultConfig();
    PersonalityEngine engine;
    SensorSnapshot snap{};
    snap.musicActive = true;
    snap.beatDetected = true;

    cfg.danceStyle = DanceStyle::Equalizer;
    PersonalityOutput d0 = engine.update(snap, cfg, 1000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Dancing), static_cast<uint8_t>(d0.state));
    TEST_ASSERT_EQUAL_UINT8(0u, d0.danceVariant);

    cfg.danceStyle = DanceStyle::Groove;
    PersonalityOutput d1 = engine.update(snap, cfg, 1100u);
    TEST_ASSERT_EQUAL_UINT8(1u, d1.danceVariant);

    cfg.danceStyle = DanceStyle::Rave;
    PersonalityOutput d2 = engine.update(snap, cfg, 1200u);
    TEST_ASSERT_EQUAL_UINT8(2u, d2.danceVariant);

    // Random picks a fresh variant in [0..2] each time dance starts or simDanceSeq bumps
    cfg.danceStyle = DanceStyle::Random;
    snap.musicActive = false;
    snap.beatDetected = false;
    engine.update(snap, cfg, 1300u);

    snap.musicActive = true;
    snap.beatDetected = true;
    snap.simDanceSeq = 1u;
    PersonalityOutput r1 = engine.update(snap, cfg, 1400u);
    TEST_ASSERT_TRUE(r1.danceVariant <= 2u);

    snap.simDanceSeq = 2u;
    PersonalityOutput r2 = engine.update(snap, cfg, 1500u);
    TEST_ASSERT_TRUE(r2.danceVariant <= 2u);
    TEST_ASSERT_TRUE(r2.danceVariant != r1.danceVariant);
}

void test_surprised_cooldown_and_chime_preemption() {
    DottieConfig cfg = makeDefaultConfig();
    PersonalityEngine engine;
    SensorSnapshot snap{};

    // Surprised emits ModeClick once, then cooldown suppresses repeat within 1500 ms
    snap.micLevel = 0.92f;
    PersonalityOutput s1 = engine.update(snap, cfg, 1000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Surprised), static_cast<uint8_t>(s1.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::ModeClick), static_cast<uint8_t>(s1.sound));

    // Chime immediately preempts Surprised hold
    snap.micLevel = 0.0f;
    snap.chimeActive = true;
    PersonalityOutput chime = engine.update(snap, cfg, 1100u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::ChimeParked), static_cast<uint8_t>(chime.state));

    // Chime hold expires after 2600 ms
    snap.chimeActive = false;
    PersonalityOutput afterChime = engine.update(snap, cfg, 3800u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle), static_cast<uint8_t>(afterChime.state));
}

void test_corner_preemption_scared_and_seamless_high_g_transition() {
    DottieConfig cfg = makeDefaultConfig();
    PersonalityEngine engine;
    SensorSnapshot snap{};

    // Left corner preempted immediately by Right corner
    snap.latG = -0.7f;
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardCornerLeft),
                            static_cast<uint8_t>(engine.update(snap, cfg, 100u).state));
    snap.latG = 0.7f;
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardCornerRight),
                            static_cast<uint8_t>(engine.update(snap, cfg, 200u).state));

    // Scared overrides HardBrake and transitions seamlessly to HardCornerRight when Scared hold expires
    snap.lonG = -1.0f;
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Scared),
                            static_cast<uint8_t>(engine.update(snap, cfg, 300u).state));
    snap.lonG = 0.0f;
    PersonalityOutput seamless = engine.update(snap, cfg, 1250u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardCornerRight),
                            static_cast<uint8_t>(seamless.state));
}

void test_reset_reaction_hold_clears_stationary_and_nan_resilience() {
    DottieConfig cfg = makeDefaultConfig();
    PersonalityEngine engine;
    SensorSnapshot snap{};

    engine.update(snap, cfg, 1000u);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Sleepy),
                            static_cast<uint8_t>(engine.update(snap, cfg, 125000u).state));

    // resetReactionHold resets stationary timer so Sleepy does not re-latch on next frame
    engine.resetReactionHold();
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Idle),
                            static_cast<uint8_t>(engine.update(snap, cfg, 125050u).state));

    // NaN sensor values remain finite in pose output
    snap.lonG = std::numeric_limits<float>::quiet_NaN();
    snap.latG = std::numeric_limits<float>::quiet_NaN();
    snap.speedKmh = std::numeric_limits<float>::quiet_NaN();
    PersonalityOutput safeOut = engine.update(snap, cfg, 125100u);
    TEST_ASSERT_TRUE(std::isfinite(safeOut.pose.eyeOffsetX));
    TEST_ASSERT_TRUE(std::isfinite(safeOut.pose.hudIntensity));

    // DanceStyle::Random stays stable across consecutive frames while continuously dancing
    cfg.danceStyle = DanceStyle::Random;
    snap = SensorSnapshot{};
    snap.musicActive = true;
    snap.beatDetected = true;
    const uint8_t v0 = engine.update(snap, cfg, 126000u).danceVariant;
    const uint8_t v1 = engine.update(snap, cfg, 126100u).danceVariant;
    TEST_ASSERT_EQUAL_UINT8(v0, v1);
}

void test_sleepy_wakes_directly_to_dancing_and_chime() {
    PersonalityEngine engine;
    DottieConfig cfg;
    cfg.danceEnabled = true;
    cfg.chimeEnabled = true;

    SensorSnapshot snap{};
    engine.update(snap, cfg, 1000u);
    TEST_ASSERT_EQUAL(ReactionState::Sleepy, engine.update(snap, cfg, 122000u).state);

    // Music immediately wakes Sleepy -> Dancing
    snap.musicActive = true;
    TEST_ASSERT_EQUAL(ReactionState::Dancing, engine.update(snap, cfg, 122100u).state);

    // Return to Sleepy after music stops and idle timeout elapses
    snap.musicActive = false;
    engine.update(snap, cfg, 123000u);
    TEST_ASSERT_EQUAL(ReactionState::Sleepy, engine.update(snap, cfg, 245000u).state);

    // Chime while parked immediately wakes Sleepy -> ChimeParked
    snap.chimeActive = true;
    TEST_ASSERT_EQUAL(ReactionState::ChimeParked, engine.update(snap, cfg, 245100u).state);

    // Chime while driving transitions to ChimeDriving
    snap.gpsFix = true;
    snap.speedKmh = 35.0f;
    TEST_ASSERT_EQUAL(ReactionState::ChimeDriving, engine.update(snap, cfg, 245200u).state);
}

void test_sim_bored_and_tired_states_and_poses() {
    PersonalityEngine engine;
    DottieConfig cfg;

    SensorSnapshot snap{};
    engine.update(snap, cfg, 1000u);

    // simTired -> ReactionState::Sleepy ("sleepy" slot)
    snap.simTired = true;
    const PersonalityOutput tiredOut = engine.update(snap, cfg, 1200u);
    TEST_ASSERT_EQUAL(ReactionState::Sleepy, tiredOut.state);

    // simBored -> ReactionState::Idle + IdleMood::Chill ("idle" slot) with look-around + half-lidded eyes
    snap.simTired = false;
    snap.simBored = true;
    PersonalityOutput boredOut{};
    for (uint32_t t = 1300u; t <= 2200u; t += 100u) {
        boredOut = engine.update(snap, cfg, t);
    }
    TEST_ASSERT_EQUAL(ReactionState::Idle, boredOut.state);
    TEST_ASSERT_EQUAL(IdleMood::Chill, boredOut.mood);
    TEST_ASSERT_TRUE(boredOut.pose.lidTop > 0.2f);
    TEST_ASSERT_TRUE(std::fabs(boredOut.pose.eyeOffsetX) > 0.05f);
}

void test_obd_coolant_overheat_alert_and_obd_high_speed() {
    PersonalityEngine eng;
    DottieConfig cfg = makeDefaultConfig();
    SensorSnapshot snap{};
    ObdSnapshot obd{};
    obd.linkAlive = true;
    obd.hasSpd = true;
    obd.speedKmh = 110.0f;
    obd.hasClt = true;
    obd.coolantC = 90.0f;

    PersonalityOutput out1 = eng.update(snap, obd, cfg, 100);
    TEST_ASSERT_EQUAL(ReactionState::HighSpeed, out1.state);

    obd.coolantC = 108.0f;
    PersonalityOutput out2 = eng.update(snap, obd, cfg, 200);
    TEST_ASSERT_EQUAL(ReactionState::ObdAlert, out2.state);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_priority_brake_overrides_dance_and_holds_without_flicker);
    RUN_TEST(test_cornering_leans_eyes_proportionally);
    RUN_TEST(test_high_speed_and_prolonged_idle_sleepy);
    RUN_TEST(test_dance_config_and_priority_accel_over_corner);
    RUN_TEST(test_mood_rotation_blink_and_rollover);
    RUN_TEST(test_scared_panic_stop_and_surprised_loud_noise);
    RUN_TEST(test_chime_parked_vs_driving_and_high_g_priority);
    RUN_TEST(test_dance_style_variants_and_random_roll);
    RUN_TEST(test_surprised_cooldown_and_chime_preemption);
    RUN_TEST(test_corner_preemption_scared_and_seamless_high_g_transition);
    RUN_TEST(test_reset_reaction_hold_clears_stationary_and_nan_resilience);
    RUN_TEST(test_sleepy_wakes_directly_to_dancing_and_chime);
    RUN_TEST(test_sim_bored_and_tired_states_and_poses);
    RUN_TEST(test_obd_coolant_overheat_alert_and_obd_high_speed);
    return UNITY_END();
}
