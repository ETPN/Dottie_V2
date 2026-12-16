#include "SolarCalc.h"

#include <cmath>

namespace SolarCalc {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;
constexpr double kCivilSunsetElevationDeg = -0.833;
constexpr int kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    int days = kDaysInMonth[month - 1];
    if (month == 2 && isLeapYear(year)) {
        days += 1;
    }
    return days;
}

int computeDayOfYear(int year, int month, int day) {
    int doy = 0;
    for (int m = 1; m < month; ++m) {
        doy += daysInMonth(year, m);
    }
    return doy + day;
}

}  // namespace

bool isNightUtc(
    int year,
    int month,
    int day,
    int hour,
    int minute,
    double latDeg,
    double lonDeg,
    bool hasValidFix
) {
    if (!hasValidFix || year < 2024) {
        return false;
    }
    if (month < 1 || month > 12 || day < 1 || hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return false;
    }
    if (!std::isfinite(latDeg) || !std::isfinite(lonDeg)) {
        return false;
    }
    if (std::abs(latDeg) > 90.0 || std::abs(lonDeg) > 180.0) {
        return false;
    }

    if (day > daysInMonth(year, month)) {
        return false;
    }

    const int dayOfYear = computeDayOfYear(year, month, day);
    const double daysInYear = isLeapYear(year) ? 366.0 : 365.0;
    const double fracHour = static_cast<double>(hour) + static_cast<double>(minute) / 60.0;

    // NOAA Solar Calculation equations
    const double gamma =
        (2.0 * kPi / daysInYear) * ((static_cast<double>(dayOfYear) - 1.0) + (fracHour - 12.0) / 24.0);

    const double eqtime = 229.18 * (
        0.000075
        + 0.001868 * std::cos(gamma)
        - 0.032077 * std::sin(gamma)
        - 0.014615 * std::cos(2.0 * gamma)
        - 0.040849 * std::sin(2.0 * gamma)
    );

    const double decl =
        0.006918
        - 0.399912 * std::cos(gamma)
        + 0.070257 * std::sin(gamma)
        - 0.006758 * std::cos(2.0 * gamma)
        + 0.000907 * std::sin(2.0 * gamma)
        - 0.002697 * std::cos(3.0 * gamma)
        + 0.00148 * std::sin(3.0 * gamma);

    double trueSolarTimeMin = std::fmod(
        static_cast<double>(hour) * 60.0 + static_cast<double>(minute) + eqtime + 4.0 * lonDeg,
        1440.0
    );
    if (trueSolarTimeMin < 0.0) {
        trueSolarTimeMin += 1440.0;
    }

    const double hourAngleDeg = trueSolarTimeMin / 4.0 - 180.0;
    const double hourAngleRad = hourAngleDeg * kDegToRad;
    const double latRad = latDeg * kDegToRad;

    double sinElev =
        std::sin(latRad) * std::sin(decl)
        + std::cos(latRad) * std::cos(decl) * std::cos(hourAngleRad);
    if (sinElev > 1.0) {
        sinElev = 1.0;
    } else if (sinElev < -1.0) {
        sinElev = -1.0;
    }

    const double elevDeg = std::asin(sinElev) * kRadToDeg;
    return elevDeg < kCivilSunsetElevationDeg;
}

}  // namespace SolarCalc
