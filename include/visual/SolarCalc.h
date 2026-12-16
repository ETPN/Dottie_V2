#pragma once

namespace SolarCalc {

bool isNightUtc(
    int year,
    int month,
    int day,
    int hour,
    int minute,
    double latDeg,
    double lonDeg,
    bool hasValidFix
);

}  // namespace SolarCalc
