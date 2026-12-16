#pragma once

#include <cstdint>

class FuelEconomyCalc {
public:
    void resetSession();
    void resetTrip();

    void setTankCapacityL(float liters);
    float tankCapacityL() const { return tankCapacityL_; }

    void onMaf(float mafGps, uint32_t nowMs);
    void onSpeed(float speedKmh, uint32_t nowMs);
    void onFuelLevel(float pct, uint32_t nowMs);

    void markMafUnavailable();
    void markFuelLevelUnavailable();

    bool compute(uint8_t derivedPid, float& outSiVal) const;

    double tripDistKm() const { return tripDistKm_; }
    double tripFuelL() const { return tripFuelL_; }
    float filteredFuelPct() const { return filteredFuelPct_; }

private:
    float tankCapacityL_ = 50.0f;

    bool hasMaf_ = false;
    float lastMafGps_ = 0.0f;
    uint32_t lastMafMs_ = 0;

    bool hasSpeed_ = false;
    float lastSpeedKmh_ = 0.0f;
    uint32_t lastSpeedMs_ = 0;

    bool hasFuelLevel_ = false;
    float filteredFuelPct_ = 0.0f;
    uint32_t lastFuelLevelMs_ = 0;

    bool hasLastIntegrateMs_ = false;
    uint32_t lastIntegrateMs_ = 0;
    double tripDistKm_ = 0.0;
    double tripFuelL_ = 0.0;
};
