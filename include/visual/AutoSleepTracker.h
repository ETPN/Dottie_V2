#pragma once

#include <cstdint>

#include "SensorSnapshot.h"

class AutoSleepTracker {
public:
    void reset(uint32_t nowMs);
    void notifyActivity(uint32_t nowMs);
    bool update(const SensorSnapshot& snap, uint16_t autoOffMinutes, uint32_t nowMs,
                bool wakeOnMusic = true, bool wakeOnChime = true);
    bool isScreenOff() const { return screenOff_; }

private:
    bool initialized_ = false;
    bool screenOff_ = false;
    uint32_t lastActivityMs_ = 0;
};
