#include "SimulatorOverride.h"

#include <cmath>
#include <cstring>

namespace {

bool isWindowActive(bool enabled, uint32_t startMs, uint32_t durationMs, uint32_t nowMs) {
    return enabled && durationMs > 0u && static_cast<uint32_t>(nowMs - startMs) < durationMs;
}

}  // namespace

void SimulatorOverride::triggerBrake(uint32_t nowMs, uint32_t durationMs, float brakeG) {
    gMode_ = GMode::Brake;
    lonGValue_ = std::isfinite(brakeG) ? brakeG : -0.8f;
    gStartMs_ = nowMs;
    gDurationMs_ = durationMs;
}

void SimulatorOverride::triggerAccel(uint32_t nowMs, uint32_t durationMs, float accelG) {
    gMode_ = GMode::Accel;
    lonGValue_ = std::isfinite(accelG) ? accelG : 0.7f;
    gStartMs_ = nowMs;
    gDurationMs_ = durationMs;
}

void SimulatorOverride::triggerCorner(float latG, uint32_t nowMs, uint32_t durationMs) {
    gMode_ = GMode::Corner;
    cornerLatG_ = std::isfinite(latG) ? latG : 0.0f;
    gStartMs_ = nowMs;
    gDurationMs_ = durationMs;
}

void SimulatorOverride::triggerScared(uint32_t nowMs, uint32_t durationMs, float scaredG) {
    gMode_ = GMode::Scared;
    lonGValue_ = std::isfinite(scaredG) ? scaredG : -1.15f;
    gStartMs_ = nowMs;
    gDurationMs_ = durationMs;
}

void SimulatorOverride::triggerSurprised(uint32_t nowMs, uint32_t durationMs) {
    surprisedActive_ = true;
    surprisedStartMs_ = nowMs;
    surprisedDurationMs_ = durationMs;
}

void SimulatorOverride::triggerChime(uint32_t nowMs, uint32_t durationMs) {
    chimeActive_ = true;
    chimeStartMs_ = nowMs;
    chimeDurationMs_ = durationMs;
}

void SimulatorOverride::triggerDance(uint32_t nowMs, uint32_t durationMs) {
    danceActive_ = true;
    danceStartMs_ = nowMs;
    danceDurationMs_ = durationMs;
    ++danceSeq_;
}

void SimulatorOverride::triggerBored(uint32_t nowMs, uint32_t durationMs) {
    boredActive_ = true;
    boredStartMs_ = nowMs;
    boredDurationMs_ = durationMs;
}

void SimulatorOverride::triggerTired(uint32_t nowMs, uint32_t durationMs) {
    tiredActive_ = true;
    tiredStartMs_ = nowMs;
    tiredDurationMs_ = durationMs;
}

void SimulatorOverride::setSpeedKmh(float kmh, uint32_t nowMs, uint32_t durationMs) {
    speedActive_ = true;
    speedKmh_ = (std::isfinite(kmh) && kmh >= 0.0f) ? kmh : 0.0f;
    speedStartMs_ = nowMs;
    speedDurationMs_ = durationMs;
}

void SimulatorOverride::clearReactions() {
    gMode_ = GMode::None;
    lonGValue_ = 0.0f;
    cornerLatG_ = 0.0f;
    gStartMs_ = 0;
    gDurationMs_ = 0;

    danceActive_ = false;
    danceStartMs_ = 0;
    danceDurationMs_ = 0;

    surprisedActive_ = false;
    surprisedStartMs_ = 0;
    surprisedDurationMs_ = 0;

    chimeActive_ = false;
    chimeStartMs_ = 0;
    chimeDurationMs_ = 0;

    boredActive_ = false;
    boredStartMs_ = 0;
    boredDurationMs_ = 0;

    tiredActive_ = false;
    tiredStartMs_ = 0;
    tiredDurationMs_ = 0;
}

void SimulatorOverride::clear() {
    clearReactions();

    speedActive_ = false;
    speedKmh_ = 0.0f;
    speedStartMs_ = 0;
    speedDurationMs_ = 0;

    obdPidActive_ = false;
    obdDtcActive_ = false;
    obdDtcCount_ = 0;
    obdMil_ = false;
}

void SimulatorOverride::setObdPid(uint8_t pid, float siVal, uint32_t nowMs, uint32_t durationMs) {
    obdPidActive_ = true;
    obdPidId_ = pid;
    obdPidVal_ = std::isfinite(siVal) ? siVal : 0.0f;
    obdPidStartMs_ = nowMs;
    obdPidDurationMs_ = durationMs;
}

void SimulatorOverride::setObdDtcs(const ObdDtcEntry* entries, uint8_t count, bool milOn) {
    obdDtcActive_ = true;
    obdMil_ = milOn;
    obdDtcCount_ = (count < ObdDtcMsg::kMaxDtcs) ? count : ObdDtcMsg::kMaxDtcs;
    for (uint8_t i = 0; i < obdDtcCount_; ++i) {
        obdDtcs_[i] = entries[i];
    }
}

void SimulatorOverride::clearObdDtcs() {
    obdDtcActive_ = false;
    obdMil_ = false;
    obdDtcCount_ = 0;
}

void SimulatorOverride::applyObd(ObdSnapshot& obd, uint32_t nowMs) const {
    bool sim = false;
    if (isWindowActive(obdPidActive_, obdPidStartMs_, obdPidDurationMs_, nowMs)) {
        obd.linkAlive = true;
        std::strcpy(obd.btState, "up");
        std::strcpy(obd.elmState, "ready");
        obd.wantedPid = obdPidId_;
        obd.wantedValSi = obdPidVal_;
        obd.wantedValid = true;
        if (obdPidId_ == 0x0C) { obd.hasRpm = true; obd.rpm = obdPidVal_; }
        if (obdPidId_ == 0x0D) { obd.hasSpd = true; obd.speedKmh = obdPidVal_; }
        if (obdPidId_ == 0x05) { obd.hasClt = true; obd.coolantC = obdPidVal_; }
        sim = true;
    }
    if (obdDtcActive_) {
        obd.linkAlive = true;
        std::strcpy(obd.btState, "up");
        std::strcpy(obd.elmState, "ready");
        obd.milOn = obdMil_;
        obd.dtcCount = obdDtcCount_;
        obd.dtcTotal = obdDtcCount_;
        for (uint8_t i = 0; i < obdDtcCount_; ++i) {
            obd.dtcs[i] = obdDtcs_[i];
        }
        sim = true;
    }
    obd.simActive = sim;
}

void SimulatorOverride::apply(SensorSnapshot& snap, uint32_t nowMs) const {
    bool anyActive = false;

    if (isWindowActive(gMode_ != GMode::None, gStartMs_, gDurationMs_, nowMs)) {
        switch (gMode_) {
            case GMode::Brake:
                snap.lonG = lonGValue_;
                snap.latG = 0.0f;
                break;
            case GMode::Accel:
                snap.lonG = lonGValue_;
                snap.latG = 0.0f;
                break;
            case GMode::Corner:
                snap.lonG = 0.0f;
                snap.latG = cornerLatG_;
                break;
            case GMode::Scared:
                snap.lonG = lonGValue_;
                snap.latG = 0.0f;
                break;
            case GMode::None:
                break;
        }
        snap.imuPresent = true;
        anyActive = true;
    }

    const bool simChimeActive = isWindowActive(chimeActive_, chimeStartMs_, chimeDurationMs_, nowMs);

    if (isWindowActive(danceActive_, danceStartMs_, danceDurationMs_, nowMs)) {
        const uint32_t elapsed = static_cast<uint32_t>(nowMs - danceStartMs_);
        snap.musicActive = true;
        snap.beatDetected = (elapsed % 480u) < 120u;
        snap.micLevel = snap.beatDetected ? 0.9f : 0.55f;
        snap.micPresent = true;
        if (!simChimeActive) {
            snap.chimeActive = false;
            snap.chimeFreqHz = 0;
        }
        anyActive = true;
    }

    if (isWindowActive(surprisedActive_, surprisedStartMs_, surprisedDurationMs_, nowMs)) {
        snap.musicActive = false;
        snap.beatDetected = false;
        snap.micLevel = 0.95f;
        snap.micPresent = true;
        if (!simChimeActive) {
            snap.chimeActive = false;
            snap.chimeFreqHz = 0;
        }
        anyActive = true;
    }

    if (simChimeActive) {
        snap.chimeActive = true;
        snap.chimeFreqHz = 1000u;
        snap.micPresent = true;
        anyActive = true;
    }

    if (isWindowActive(boredActive_, boredStartMs_, boredDurationMs_, nowMs)) {
        snap.simBored = true;
        anyActive = true;
    }

    if (isWindowActive(tiredActive_, tiredStartMs_, tiredDurationMs_, nowMs)) {
        snap.simTired = true;
        anyActive = true;
    }

    if (isWindowActive(speedActive_, speedStartMs_, speedDurationMs_, nowMs)) {
        snap.speedKmh = speedKmh_;
        snap.gpsFix = true;
        snap.gpsPresent = true;
        if (snap.gpsSats < 8) {
            snap.gpsSats = 8;
        }
        anyActive = true;
    }

    snap.simActive = anyActive;
    snap.simDanceSeq = danceSeq_;
}
