#ifndef DOTTIE_NATIVE_TEST

#include <Arduino.h>

#include "AutoSleepTracker.h"
#include "BuzzerAudio.h"
#include "ConfigModel.h"
#include "ConfigStore.h"
#include "DisplayManager.h"
#include "GifPlayer.h"
#include "PersonalityEngine.h"
#include "Renderer.h"
#include "SensorHub.h"
#include "SolarCalc.h"
#include "WebPortal.h"

namespace {

DottieConfig gCfg;
ConfigStore gStore;
DisplayManager gDisplay;
Renderer gRenderer;
SensorHub gSensors;
PersonalityEngine gPersonality;
BuzzerAudio gBuzzer;
GifPlayer gGifPlayer;
WebPortal gPortal;

uint8_t gLastBrightness = 255;
uint8_t gLastRotation = 255;
DisplayMode gLastMode = DisplayMode::Companion;
FaceStyle gLastFaceStyle = FaceStyle::Buddy;
AutoSleepTracker gSleep;
bool gScreenOff = false;
uint32_t gLastFrameUs = 0;
uint32_t gFpsWindowStartMs = 0;
uint32_t gFrameCount = 0;
uint32_t gCurrentFps = 60;
constexpr uint32_t kFramePeriodUs = 16667u;

bool resolveIsNight(const DottieConfig& cfg, const SensorSnapshot& snap) {
    if (cfg.manualNight) {
        return true;
    }
    if (cfg.dimMode == DimMode::AutoGps) {
        return SolarCalc::isNightUtc(
            snap.utcYear,
            snap.utcMonth,
            snap.utcDay,
            snap.utcHour,
            snap.utcMinute,
            snap.latDeg,
            snap.lonDeg,
            snap.gpsFix);
    }
    return false;
}

}  // namespace

void setup() {
    Serial.begin(115200);

    gStore.load(gCfg);

    const uint8_t initBri = gCfg.manualNight ? gCfg.nightBrightness : gCfg.dayBrightness;
    gDisplay.begin(gCfg.rotation, initBri);
    gLastBrightness = initBri;
    gLastRotation = gCfg.rotation;

    gBuzzer.begin();
    gBuzzer.play(SoundEvent::Boot);

    // 1.2s animated boot splash
    const uint32_t splashStartMs = millis();
    constexpr uint32_t kSplashDurationMs = 1200u;
    while (true) {
        const uint32_t nowMs = millis();
        const uint32_t elapsed = nowMs - splashStartMs;
        const float progress = (elapsed >= kSplashDurationMs)
                                   ? 1.0f
                                   : static_cast<float>(elapsed) / static_cast<float>(kSplashDurationMs);

        gRenderer.drawBootSplash(gDisplay.canvas(), progress, gCfg);
        gDisplay.pushFrame();

        if (elapsed >= kSplashDurationMs) {
            gBuzzer.update(millis(), gCfg.buzzerEnabled);
            break;
        }
        for (int slice = 0; slice < 3; ++slice) {
            gBuzzer.update(millis(), gCfg.buzzerEnabled);
            delay(5);
        }
    }

    gSensors.begin(gCfg);
    gGifPlayer.begin();
    gPortal.setProgressCallback([](const char* title, int pct, const char* detail) {
        if (gScreenOff) {
            gScreenOff = false;
            const bool isNight = resolveIsNight(gCfg, gSensors.snapshot());
            gDisplay.setScreenOff(false, isNight ? gCfg.nightBrightness : gCfg.dayBrightness);
        }
        gRenderer.drawTransferOverlay(gDisplay.canvas(), title, pct, detail, gCfg);
        gDisplay.pushFrame();
    });
    gPortal.begin(gCfg, gStore, gSensors, gBuzzer, gGifPlayer);
    gLastMode = gCfg.mode;
    gLastFaceStyle = gCfg.faceStyle;

    const uint32_t startMs = millis();
    gLastFrameUs = micros();
    gFpsWindowStartMs = startMs;
    gSleep.reset(startMs);
}

void loop() {
    gPortal.handleClient();
    const uint32_t nowMs = millis();

    if (gPortal.consumeActivity()) {
        gSleep.notifyActivity(nowMs);
    }
    if (gPortal.consumeSimReset()) {
        gPersonality.resetReactionHold();
    }
    const bool micGated = gCfg.buzzerEnabled && gBuzzer.isPlaying();
    gSensors.update(gCfg, nowMs, micGated);

    uint16_t learnedHz = 0;
    if (gSensors.consumeLearnedChime(learnedHz) && learnedHz >= 750u && learnedHz <= 3500u) {
        gCfg.chimeFreqHz = learnedHz;
        gCfg.chimeEnabled = true;
        gStore.save(gCfg);
        gBuzzer.play(SoundEvent::CalibrateOk);
    }

    const ButtonAction btn = gSensors.pollButton(nowMs);
    if (btn != ButtonAction::None) {
        gSleep.notifyActivity(nowMs);
        if (gScreenOff) {
            // Wake screen on first press without mutating mode/night/mute
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::ShortPress) {
            gCfg.mode = (gCfg.mode == DisplayMode::Companion)
                            ? DisplayMode::Speedometer
                            : DisplayMode::Companion;
            gStore.save(gCfg);
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::LongPress) {
            gCfg.manualNight = !gCfg.manualNight;
            gStore.save(gCfg);
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::DoublePress) {
            gCfg.buzzerEnabled = !gCfg.buzzerEnabled;
            gStore.save(gCfg);
            if (gCfg.buzzerEnabled) {
                gBuzzer.play(SoundEvent::ModeClick);
            }
        }
    }

    const SensorSnapshot& snap = gSensors.snapshot();
    const bool isNight = resolveIsNight(gCfg, snap);
    const uint8_t targetBri = isNight ? gCfg.nightBrightness : gCfg.dayBrightness;

    const bool screenOff = gSleep.update(snap, gCfg.autoOffMinutes, nowMs,
                                         gCfg.danceEnabled, gCfg.chimeEnabled);
    if (screenOff != gScreenOff) {
        gScreenOff = screenOff;
        gDisplay.setScreenOff(screenOff, targetBri);
        gLastBrightness = screenOff ? 0 : targetBri;
        if (!screenOff) {
            gGifPlayer.closeActive();
            gRenderer.invalidateCache();
        }
    } else if (!screenOff && targetBri != gLastBrightness) {
        gDisplay.setBrightness(targetBri);
        gLastBrightness = targetBri;
    }
    if (gCfg.rotation != gLastRotation) {
        gDisplay.setRotation(gCfg.rotation);
        gLastRotation = gCfg.rotation;
        gRenderer.invalidateCache();
    }
    if (gCfg.mode != gLastMode || gCfg.faceStyle != gLastFaceStyle) {
        gGifPlayer.closeActive();
        gRenderer.invalidateCache();
        gLastMode = gCfg.mode;
        gLastFaceStyle = gCfg.faceStyle;
    }

    const PersonalityOutput p = gPersonality.update(snap, gCfg, nowMs);
    if (!screenOff && p.sound != SoundEvent::None) {
        gBuzzer.play(p.sound);
    }
    gBuzzer.update(nowMs, gCfg.buzzerEnabled);

    const uint32_t nowUs = micros();
    const uint32_t elapsedUs = static_cast<uint32_t>(nowUs - gLastFrameUs);
    if (elapsedUs >= kFramePeriodUs) {
        gLastFrameUs = (elapsedUs > (kFramePeriodUs + 4000u)) ? nowUs : (gLastFrameUs + kFramePeriodUs);
        if (!screenOff) {
            ++gFrameCount;
        }

        const uint32_t fpsElapsed = nowMs - gFpsWindowStartMs;
        if (fpsElapsed >= 1000u) {
            gCurrentFps = (gFrameCount * 1000u) / fpsElapsed;
            gFrameCount = 0;
            gFpsWindowStartMs = nowMs;
        }

        gPortal.setRuntimeState(p, isNight, screenOff ? 0u : gCurrentFps, screenOff);
        if (!screenOff) {
            const DirtyRect dirty = gRenderer.renderFrame(gDisplay.canvas(), p, snap, gCfg, isNight, nowMs, &gGifPlayer);
            gDisplay.pushDirty(dirty);
        }
    }

    yield();
}

#endif
