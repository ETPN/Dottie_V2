#include "FuelEconomyCalc.h"

#include <cmath>

namespace {

constexpr float kStoichAfr = 14.7f;
constexpr float kGasolineDensityGPerL = 745.0f;
constexpr float kAirGramsPerLiterFuel = kStoichAfr * kGasolineDensityGPerL;  // 10951.5 g/L
constexpr float kMaxInstantKmPerL = 42.5f;   // ~99.9 MPG
constexpr float kMinRangeKmPerL = 2.0f;      // ~4.7 MPG
constexpr float kMaxRangeKmPerL = 35.0f;     // ~82.3 MPG
constexpr float kSeedRangeKmPerL = 10.0f;    // ~23.5 MPG startup blend
constexpr float kSeedDistKm = 2.0f;
constexpr double kMaxIntegrateDtSec = 5.0;
constexpr uint32_t kSpeedStaleMs = 5000u;
constexpr float kFuelLevelEmaAlpha = 0.15f;

float clampf(float v, float lo, float hi) {
    if (!std::isfinite(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

}  // namespace

void FuelEconomyCalc::resetSession() {
    hasMaf_ = false;
    lastMafGps_ = 0.0f;
    lastMafMs_ = 0;

    hasSpeed_ = false;
    lastSpeedKmh_ = 0.0f;
    lastSpeedMs_ = 0;

    hasFuelLevel_ = false;
    filteredFuelPct_ = 0.0f;
    lastFuelLevelMs_ = 0;

    resetTrip();
}

void FuelEconomyCalc::resetTrip() {
    hasLastIntegrateMs_ = false;
    lastIntegrateMs_ = 0;
    tripDistKm_ = 0.0;
    tripFuelL_ = 0.0;
}

void FuelEconomyCalc::setTankCapacityL(float liters) {
    if (!std::isfinite(liters)) {
        return;
    }
    tankCapacityL_ = clampf(liters, 15.0f, 200.0f);
}

void FuelEconomyCalc::onMaf(float mafGps, uint32_t nowMs) {
    if (!std::isfinite(mafGps) || mafGps < 0.0f) {
        mafGps = 0.0f;
    }

    if (hasLastIntegrateMs_) {
        const double dt = static_cast<double>(static_cast<uint32_t>(nowMs - lastIntegrateMs_)) * 0.001;
        if (dt > 0.0 && dt <= kMaxIntegrateDtSec) {
            tripFuelL_ += (static_cast<double>(mafGps) / static_cast<double>(kAirGramsPerLiterFuel)) * dt;
            if (hasSpeed_ && static_cast<uint32_t>(nowMs - lastSpeedMs_) <= kSpeedStaleMs) {
                tripDistKm_ += (static_cast<double>(lastSpeedKmh_) / 3600.0) * dt;
            }
        }
    }

    lastMafGps_ = mafGps;
    hasMaf_ = true;
    lastMafMs_ = nowMs;
    lastIntegrateMs_ = nowMs;
    hasLastIntegrateMs_ = true;
}

void FuelEconomyCalc::onSpeed(float speedKmh, uint32_t nowMs) {
    if (!std::isfinite(speedKmh) || speedKmh < 0.0f) {
        speedKmh = 0.0f;
    }
    lastSpeedKmh_ = speedKmh;
    hasSpeed_ = true;
    lastSpeedMs_ = nowMs;
}

void FuelEconomyCalc::onFuelLevel(float pct, uint32_t nowMs) {
    const float clamped = clampf(pct, 0.0f, 100.0f);
    if (!hasFuelLevel_) {
        filteredFuelPct_ = clamped;
    } else {
        filteredFuelPct_ += kFuelLevelEmaAlpha * (clamped - filteredFuelPct_);
    }
    hasFuelLevel_ = true;
    lastFuelLevelMs_ = nowMs;
}

void FuelEconomyCalc::markMafUnavailable() {
    hasMaf_ = false;
}

void FuelEconomyCalc::markFuelLevelUnavailable() {
    hasFuelLevel_ = false;
}

bool FuelEconomyCalc::compute(uint8_t derivedPid, float& outSiVal) const {
    switch (derivedPid) {
        case 0xF3: {  // Fuel Burn Rate (L/H)
            if (!hasMaf_) return false;
            outSiVal = (lastMafGps_ * 3600.0f) / kAirGramsPerLiterFuel;
            return true;
        }
        case 0xF0: {  // Instant Economy (KM/L)
            if (!hasMaf_ || !hasSpeed_) return false;
            if (lastSpeedKmh_ < 1.0f) {
                outSiVal = 0.0f;
                return true;
            }
            const float fuelLph = (lastMafGps_ * 3600.0f) / kAirGramsPerLiterFuel;
            if (fuelLph <= 0.05f) {
                outSiVal = kMaxInstantKmPerL;
                return true;
            }
            outSiVal = clampf(lastSpeedKmh_ / fuelLph, 0.0f, kMaxInstantKmPerL);
            return true;
        }
        case 0xF1: {  // Trip Avg Economy (KM/L)
            if (!hasMaf_ || !hasSpeed_) return false;
            if (tripFuelL_ <= 0.0005 || tripDistKm_ <= 0.0) {
                outSiVal = 0.0f;
                return true;
            }
            outSiVal = clampf(static_cast<float>(tripDistKm_ / tripFuelL_), 0.0f, kMaxInstantKmPerL);
            return true;
        }
        case 0xF2: {  // Range / Distance to Empty (KM)
            if (!hasMaf_ || !hasSpeed_ || !hasFuelLevel_) return false;
            float effectiveKmPerL = kSeedRangeKmPerL;
            if (tripFuelL_ > 0.005 && tripDistKm_ > 0.0) {
                const float rawTrip = clampf(static_cast<float>(tripDistKm_ / tripFuelL_),
                                             kMinRangeKmPerL, kMaxRangeKmPerL);
                const float d = static_cast<float>(tripDistKm_);
                effectiveKmPerL = (d * rawTrip + kSeedDistKm * kSeedRangeKmPerL) / (d + kSeedDistKm);
            }
            outSiVal = tankCapacityL_ * (filteredFuelPct_ / 100.0f) * effectiveKmPerL;
            return true;
        }
        default:
            return false;
    }
}
