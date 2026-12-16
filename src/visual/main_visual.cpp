#ifndef DOTTIE_NATIVE_TEST

#include <Arduino.h>
#include <cstring>

#include "AutoSleepTracker.h"
#include "BuzzerAudio.h"
#include "ConfigModel.h"
#include "ConfigStore.h"
#include "DisplayManager.h"
#include "GifPlayer.h"
#include "ObdLink.h"
#include "PersonalityEngine.h"
#include "PidCatalog.h"
#include "Pins.h"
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
ObdLink gObdLink;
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
constexpr uint32_t kDtcPopupMs = 12000u;
constexpr uint32_t kDtcPageMs = 4000u;

bool gDtcPopupActive = false;
uint32_t gDtcPopupUntilMs = 0;
uint8_t gDtcPageIdx = 0;
uint32_t gLastDtcPageMs = 0;

bool gToastActive = false;
uint32_t gToastUntilMs = 0;
char gToastTitle[32] = "";
char gToastDetail[48] = "";
bool gToastError = false;

void showToast(const char* title, const char* detail, bool isError, uint32_t nowMs, uint32_t durationMs = 2000u) {
    gToastActive = true;
    gToastUntilMs = nowMs + durationMs;
    std::strncpy(gToastTitle, title ? title : "", sizeof(gToastTitle) - 1);
    gToastTitle[sizeof(gToastTitle) - 1] = '\0';
    std::strncpy(gToastDetail, detail ? detail : "", sizeof(gToastDetail) - 1);
    gToastDetail[sizeof(gToastDetail) - 1] = '\0';
    gToastError = isError;
    gRenderer.invalidateCache();
}

void stepWantedPid() {
    const size_t total = PidCatalog::count();
    size_t curIdx = 0;
    for (size_t i = 0; i < total; ++i) {
        const PidMeta* m = PidCatalog::byIndex(i);
        if (m && m->id == gCfg.wantedPid) {
            curIdx = i;
            break;
        }
    }
    const PidMeta* next = PidCatalog::byIndex((curIdx + 1u) % total);
    if (next != nullptr) {
        gCfg.wantedPid = next->id;
        gStore.save(gCfg);
        gObdLink.queueConfig(gCfg);
        gRenderer.invalidateCache();
    }
}

bool resolveIsNight(const DottieConfig& cfg, const SensorSnapshot& snap) {
    if (cfg.manualNight) {
        return true;
    }
    if (cfg.dimMode == DimMode::AutoGps) {
        return SolarCalc::isNightUtc(
            snap.utcYear, snap.utcMonth, snap.utcDay, snap.utcHour, snap.utcMinute,
            snap.latDeg, snap.lonDeg, snap.gpsFix);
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
#if defined(DOTTIE_OBD_UART)
    Serial2.begin(115200, SERIAL_8N1, Pins::OBD_RX, Pins::OBD_TX);
    gObdLink.queueConfig(gCfg);
#endif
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
    gPortal.begin(gCfg, gStore, gSensors, gBuzzer, gGifPlayer, &gObdLink);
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

#if defined(DOTTIE_OBD_UART)
    uint8_t rxBuf[128];
    size_t rxCount = 0;
    while (Serial2.available() > 0 && rxCount < sizeof(rxBuf)) {
        const int b = Serial2.read();
        if (b < 0) break;
        rxBuf[rxCount++] = static_cast<uint8_t>(b);
    }
    if (rxCount > 0) {
        gObdLink.feedBytes(rxBuf, rxCount, nowMs);
    }
    gObdLink.update(nowMs, gCfg);
    char txBuf[ProtoFrame::kMaxFrameLen];
    while (gObdLink.takePendingTx(txBuf, sizeof(txBuf))) {
        Serial2.print(txBuf);
    }
#endif

    ObdSnapshot obdSnap = gObdLink.snapshot();
    gSensors.simulator().applyObd(obdSnap, nowMs);

    if (gObdLink.consumeNewDtcAlert()) {
        gSleep.notifyActivity(nowMs);
        gDtcPopupActive = true;
        gDtcPopupUntilMs = nowMs + kDtcPopupMs;
        gDtcPageIdx = 0;
        gLastDtcPageMs = nowMs;
        gBuzzer.play(SoundEvent::DtcAlert);
        gRenderer.invalidateCache();
    }

    ObdAckMsg ack{};
    if (gObdLink.consumeAck(ack)) {
        if (std::strcmp(ack.op, "clear_dtc") == 0) {
            showToast(ack.ok ? "DTCs CLEARED" : "CLEAR FAILED", ack.msg, !ack.ok, nowMs, 2000u);
            if (ack.ok) {
                gBuzzer.play(SoundEvent::DtcCleared);
            }
        } else if (std::strcmp(ack.op, "reset_trip") == 0) {
            showToast(ack.ok ? "TRIP RESET" : "RESET FAILED", ack.msg, !ack.ok, nowMs, 1800u);
        }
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
            // Wake screen only; never mutate mode or clear DTCs while asleep
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::ShortPress) {
            if (gDtcPopupActive) {
                gDtcPopupActive = false;
                gRenderer.invalidateCache();
            } else {
                const uint8_t nextMode = (static_cast<uint8_t>(gCfg.mode) + 1u) % 3u;
                gCfg.mode = static_cast<DisplayMode>(nextMode);
                gStore.save(gCfg);
            }
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::DoublePress) {
            if (gCfg.mode == DisplayMode::WantedPid) {
                stepWantedPid();
                gBuzzer.play(SoundEvent::ModeClick);
            } else if (gCfg.mode == DisplayMode::DtcViewer || gDtcPopupActive) {
                if (obdSnap.dtcCount > 0u) {
                    gDtcPageIdx = static_cast<uint8_t>((gDtcPageIdx + 1u) % obdSnap.dtcCount);
                    gLastDtcPageMs = nowMs;
                    gRenderer.invalidateCache();
                }
                gBuzzer.play(SoundEvent::ModeClick);
            } else {
                gCfg.buzzerEnabled = !gCfg.buzzerEnabled;
                gStore.save(gCfg);
                if (gCfg.buzzerEnabled) {
                    gBuzzer.play(SoundEvent::ModeClick);
                }
            }
        } else if (btn == ButtonAction::QuadPress) {
            if (obdSnap.simActive) {
                gSensors.simulator().clearObdDtcs();
                showToast("DTCs CLEARED", "Simulator", false, nowMs, 2000u);
                gBuzzer.play(SoundEvent::DtcCleared);
            } else if (!obdSnap.linkAlive || std::strcmp(obdSnap.elmState, "ready") != 0) {
                showToast("OBD NOT CONNECTED", "Check BT / Ignition", true, nowMs, 2000u);
            } else {
                showToast("CLEARING DTCs...", "Mode 04", false, nowMs, 3500u);
                gObdLink.queueCommand("clear_dtc");
            }
        } else if (btn == ButtonAction::LongPress) {
            gCfg.manualNight = !gCfg.manualNight;
            gStore.save(gCfg);
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::AuxShortPress) {
            if (gCfg.mode == DisplayMode::DtcViewer || gDtcPopupActive) {
                if (obdSnap.dtcCount > 0u) {
                    gDtcPageIdx = static_cast<uint8_t>((gDtcPageIdx + 1u) % obdSnap.dtcCount);
                    gLastDtcPageMs = nowMs;
                    gRenderer.invalidateCache();
                }
            } else {
                stepWantedPid();
            }
            gBuzzer.play(SoundEvent::ModeClick);
        } else if (btn == ButtonAction::AuxLongPress) {
            gObdLink.queueCommand("scan_dtc");
            showToast("SCANNING DTCs...", "Mode 03 / 07", false, nowMs, 2000u);
            gBuzzer.play(SoundEvent::ModeClick);
        }
    }

    if (gDtcPopupActive && static_cast<int32_t>(nowMs - gDtcPopupUntilMs) >= 0) {
        gDtcPopupActive = false;
        gRenderer.invalidateCache();
    }
    if (gToastActive && static_cast<int32_t>(nowMs - gToastUntilMs) >= 0) {
        gToastActive = false;
        gRenderer.invalidateCache();
    }
    if ((gDtcPopupActive || gCfg.mode == DisplayMode::DtcViewer) && obdSnap.dtcCount > 1u &&
        (nowMs - gLastDtcPageMs) >= kDtcPageMs) {
        gLastDtcPageMs = nowMs;
        gDtcPageIdx = static_cast<uint8_t>((gDtcPageIdx + 1u) % obdSnap.dtcCount);
    }

    const SensorSnapshot& snap = gSensors.snapshot();
    const bool isNight = resolveIsNight(gCfg, snap);
    const uint8_t targetBri = isNight ? gCfg.nightBrightness : gCfg.dayBrightness;

    const bool screenOff = gSleep.update(snap, gCfg.autoOffMinutes, nowMs,
                                         gCfg.danceEnabled, gCfg.chimeEnabled, &obdSnap);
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

    const PersonalityOutput p = gPersonality.update(snap, obdSnap, gCfg, nowMs);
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
        gPortal.setObdRuntimeState(obdSnap);
        if (!screenOff) {
            VisualOverlayState ov{};
            ov.dtcPopupActive = gDtcPopupActive;
            ov.dtcPageIndex = gDtcPageIdx;
            if (gToastActive) {
                ov.toastTitle = gToastTitle;
                ov.toastDetail = gToastDetail;
                ov.toastError = gToastError;
            }
            const DirtyRect dirty = gRenderer.renderFrame(
                gDisplay.canvas(), p, snap, obdSnap, gCfg, isNight, nowMs, &gGifPlayer, &ov);
            gDisplay.pushDirty(dirty);
        }
    }

    yield();
}

#endif
