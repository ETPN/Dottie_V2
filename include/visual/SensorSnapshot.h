#pragma once

#include <cstdint>

struct SensorSnapshot {
    float lonG = 0.0f;
    float latG = 0.0f;
    float micLevel = 0.0f;
    bool beatDetected = false;
    bool musicActive = false;
    bool chimeActive = false;
    uint16_t chimeFreqHz = 0;
    float speedKmh = 0.0f;
    bool gpsFix = false;
    uint8_t gpsSats = 0;
    int utcYear = 0;
    int utcMonth = 0;
    int utcDay = 0;
    int utcHour = 0;
    int utcMinute = 0;
    double latDeg = 0.0;
    double lonDeg = 0.0;
    bool imuPresent = false;
    bool gpsPresent = false;
    bool micPresent = false;
    bool simActive = false;
    uint8_t simDanceSeq = 0;
    bool simBored = false;
    bool simTired = false;
};
