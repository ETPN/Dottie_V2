#include "AutoSleepTracker.h"

#include <cmath>

void AutoSleepTracker::reset(uint32_t nowMs) {
    lastActivityMs_ = nowMs;
    initialized_ = true;
    screenOff_ = false;
}

void AutoSleepTracker::notifyActivity(uint32_t nowMs) {
    lastActivityMs_ = nowMs;
    initialized_ = true;
    screenOff_ = false;
}

bool AutoSleepTracker::update(const SensorSnapshot& snap, uint16_t autoOffMinutes, uint32_t nowMs,
                              bool wakeOnMusic, bool wakeOnChime,
                              const ObdSnapshot* obd) {
    if (!initialized_) {
        reset(nowMs);
        return false;
    }

    if (autoOffMinutes == 0u) {
        screenOff_ = false;
        return false;
    }

    const bool obdMoving = (obd != nullptr && obd->linkAlive && obd->hasSpd && obd->speedKmh > 2.0f);
    const bool hasActivity =
        snap.simActive ||
        obdMoving ||
        (wakeOnMusic && snap.musicActive) ||
        (wakeOnChime && snap.chimeActive) ||
        (snap.imuPresent && (std::fabs(snap.lonG) >= 0.08f || std::fabs(snap.latG) >= 0.08f)) ||
        (snap.gpsFix && snap.speedKmh >= 3.0f);

    if (hasActivity) {
        lastActivityMs_ = nowMs;
        screenOff_ = false;
        return false;
    }

    if (screenOff_) {
        return true;
    }

    const uint32_t timeoutMs = static_cast<uint32_t>(autoOffMinutes) * 60000u;
    screenOff_ = ((nowMs - lastActivityMs_) >= timeoutMs);
    return screenOff_;
}
