#include <unity.h>

#include <cmath>
#include <cstdint>
#include <limits>

#include "AutoSleepTracker.h"
#include "BuzzerSequencer.h"
#include "ObdTypes.h"
#include "ConfigModel.h"
#include "PersonalityEngine.h"
#include "SensorSnapshot.h"
#include "SimulatorOverride.h"

void setUp() {}
void tearDown() {}

void test_buzzer_sequencer_plays_notes_and_respects_mute() {
    {
        BuzzerSequencer buzzer;
        TEST_ASSERT_FALSE(buzzer.isBusy());
        TEST_ASSERT_EQUAL_UINT16(0, buzzer.tick(0, false));

        buzzer.enqueue(SoundEvent::Boot);
        TEST_ASSERT_TRUE(buzzer.isBusy());

        bool sawNonZero = false;
        uint16_t lastFreq = 0;
        for (uint32_t t = 0; t <= 1000; t += 20) {
            const uint16_t freq = buzzer.tick(t, false);
            if (freq > 0) {
                sawNonZero = true;
            }
            lastFreq = freq;
        }
        TEST_ASSERT_TRUE(sawNonZero);
        TEST_ASSERT_EQUAL_UINT16(0, lastFreq);
        TEST_ASSERT_FALSE(buzzer.isBusy());
    }

    {
        BuzzerSequencer mutedBuzzer;
        mutedBuzzer.enqueue(SoundEvent::Boot);
        TEST_ASSERT_TRUE(mutedBuzzer.isBusy());

        for (uint32_t t = 0; t <= 1000; t += 20) {
            TEST_ASSERT_EQUAL_UINT16(0, mutedBuzzer.tick(t, true));
        }
        TEST_ASSERT_FALSE(mutedBuzzer.isBusy());
    }
}

void test_buzzer_sequencer_circular_buffer_and_rollover() {
    BuzzerSequencer buzzer;

    // None should not enqueue anything
    buzzer.enqueue(SoundEvent::None);
    TEST_ASSERT_FALSE(buzzer.isBusy());

    // Enqueue beyond 16-slot buffer capacity (10 * 2 notes = 20 notes)
    for (int i = 0; i < 10; ++i) {
        buzzer.enqueue(SoundEvent::HardBrake);
    }
    TEST_ASSERT_TRUE(buzzer.isBusy());

    uint32_t t = 0xFFFFFFE0u;
    int safetySteps = 0;
    bool sawTone = false;
    while (buzzer.isBusy() && safetySteps < 200) {
        const uint16_t f = buzzer.tick(t, false);
        if (f > 0) {
            sawTone = true;
        }
        t += 25u;
        ++safetySteps;
    }
    TEST_ASSERT_TRUE(sawTone);
    TEST_ASSERT_FALSE(buzzer.isBusy());
    TEST_ASSERT_EQUAL_UINT16(0, buzzer.tick(t, false));
}

void test_simulator_drives_personality_states() {
    SimulatorOverride sim;
    PersonalityEngine engine;
    DottieConfig cfg = makeDefaultConfig();

    sim.triggerDance(100, 3000);
    sim.triggerBrake(500, 500);

    SensorSnapshot s1{};
    sim.apply(s1, 200);
    PersonalityOutput o1 = engine.update(s1, cfg, 200);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Dancing), static_cast<uint8_t>(o1.state));

    SensorSnapshot s2{};
    sim.apply(s2, 550);
    PersonalityOutput o2 = engine.update(s2, cfg, 550);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::HardBrake), static_cast<uint8_t>(o2.state));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SoundEvent::HardBrake), static_cast<uint8_t>(o2.sound));

    // After brake sim + 900 ms hold expire (550 + 950 = 1500), returns to Dancing
    SensorSnapshot s3{};
    sim.apply(s3, 1500);
    PersonalityOutput o3 = engine.update(s3, cfg, 1500);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ReactionState::Dancing), static_cast<uint8_t>(o3.state));
}

void test_buzzer_all_sound_events_and_mid_note_mute() {
    const SoundEvent events[] = {
        SoundEvent::Boot,
        SoundEvent::HardBrake,
        SoundEvent::HardAccel,
        SoundEvent::ModeClick,
        SoundEvent::CalibrateOk,
    };
    for (SoundEvent ev : events) {
        BuzzerSequencer buzzer;
        buzzer.enqueue(ev);
        TEST_ASSERT_TRUE(buzzer.isBusy());
        bool sawTone = false;
        uint16_t last = 0;
        for (uint32_t t = 0; t <= 1200; t += 10) {
            const uint16_t f = buzzer.tick(t, false);
            if (f > 0) {
                sawTone = true;
            }
            last = f;
        }
        TEST_ASSERT_TRUE(sawTone);
        TEST_ASSERT_EQUAL_UINT16(0, last);
        TEST_ASSERT_FALSE(buzzer.isBusy());
    }

    // Mid-note mute immediately silences output and completes queue cleanly with 0 Hz
    BuzzerSequencer midMute;
    midMute.enqueue(SoundEvent::Boot);
    TEST_ASSERT_TRUE(midMute.tick(10, false) > 0);
    for (uint32_t t = 30; t <= 400; t += 20) {
        TEST_ASSERT_EQUAL_UINT16(0, midMute.tick(t, true));
    }
    TEST_ASSERT_FALSE(midMute.isBusy());
}

void test_simulator_scared_surprised_chime_dance_seq_and_nan_speed() {
    SimulatorOverride sim;
    SensorSnapshot snap{};

    sim.triggerScared(100, 500, -1.25f);
    sim.apply(snap, 200);
    TEST_ASSERT_TRUE(snap.simActive);
    TEST_ASSERT_TRUE(snap.imuPresent);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.25f, snap.lonG);

    sim.clearReactions();
    sim.triggerSurprised(300, 400);
    SensorSnapshot surpSnap{};
    sim.apply(surpSnap, 350);
    TEST_ASSERT_TRUE(surpSnap.simActive);
    TEST_ASSERT_FALSE(surpSnap.musicActive);
    TEST_ASSERT_TRUE(surpSnap.micLevel >= 0.9f);

    sim.triggerChime(400, 500);
    SensorSnapshot chimeSnap{};
    sim.apply(chimeSnap, 450);
    TEST_ASSERT_TRUE(chimeSnap.chimeActive);
    TEST_ASSERT_EQUAL_UINT16(1000u, chimeSnap.chimeFreqHz);

    sim.clearReactions();
    sim.triggerDance(500, 500);
    SensorSnapshot d1{};
    sim.apply(d1, 550);
    sim.triggerDance(600, 500);
    SensorSnapshot d2{};
    sim.apply(d2, 650);
    TEST_ASSERT_TRUE(d2.simDanceSeq != d1.simDanceSeq);

    // NaN speed is safely clamped to 0.0f and expired windows prune cleanly
    sim.setSpeedKmh(std::numeric_limits<float>::quiet_NaN(), 700, 300);
    SensorSnapshot nanSpd{};
    sim.apply(nanSpd, 750);
    TEST_ASSERT_TRUE(nanSpd.gpsFix);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, nanSpd.speedKmh);

    SensorSnapshot expired{};
    sim.apply(expired, 2000);
    TEST_ASSERT_FALSE(expired.simActive);

    sim.triggerBored(2100, 400);
    SensorSnapshot boredSnap{};
    sim.apply(boredSnap, 2200);
    TEST_ASSERT_TRUE(boredSnap.simActive);
    TEST_ASSERT_TRUE(boredSnap.simBored);
    TEST_ASSERT_FALSE(boredSnap.simTired);

    sim.clearReactions();
    SensorSnapshot cleared{};
    sim.apply(cleared, 2250);
    TEST_ASSERT_FALSE(cleared.simBored);
    TEST_ASSERT_FALSE(cleared.simActive);

    sim.triggerTired(2300, 400);
    SensorSnapshot tiredSnap{};
    sim.apply(tiredSnap, 2400);
    TEST_ASSERT_TRUE(tiredSnap.simActive);
    TEST_ASSERT_TRUE(tiredSnap.simTired);
    TEST_ASSERT_FALSE(tiredSnap.simBored);

    SensorSnapshot tiredExpired{};
    sim.apply(tiredExpired, 2800);
    TEST_ASSERT_FALSE(tiredExpired.simTired);
    TEST_ASSERT_FALSE(tiredExpired.simActive);
}

void test_buzzer_dtc_tones_and_autosleep_wakes_on_obd_speed() {
    BuzzerSequencer seq;
    seq.enqueue(SoundEvent::DtcAlert);
    TEST_ASSERT_TRUE(seq.tick(10, false) > 0u);
    seq.enqueue(SoundEvent::DtcCleared);
    TEST_ASSERT_TRUE(seq.isBusy());

    AutoSleepTracker sleep;
    SensorSnapshot snap{};
    ObdSnapshot obd{};
    sleep.reset(0);
    TEST_ASSERT_TRUE(sleep.update(snap, 2, 120001u, true, true, &obd));
    obd.linkAlive = true;
    obd.hasSpd = true;
    obd.speedKmh = 15.0f;
    TEST_ASSERT_FALSE(sleep.update(snap, 2, 120100u, true, true, &obd));
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_buzzer_sequencer_plays_notes_and_respects_mute);
    RUN_TEST(test_buzzer_sequencer_circular_buffer_and_rollover);
    RUN_TEST(test_simulator_drives_personality_states);
    RUN_TEST(test_buzzer_all_sound_events_and_mid_note_mute);
    RUN_TEST(test_simulator_scared_surprised_chime_dance_seq_and_nan_speed);
    RUN_TEST(test_buzzer_dtc_tones_and_autosleep_wakes_on_obd_speed);
    return UNITY_END();
}
