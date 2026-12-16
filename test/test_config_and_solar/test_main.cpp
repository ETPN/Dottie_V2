#include <unity.h>

#include <cmath>
#include <cstring>
#include <limits>

#include "AppVersion.h"
#include "AutoSleepTracker.h"
#include "ConfigModel.h"
#include "GifSlot.h"
#include "OtaManifest.h"
#include "RootCaBundle.h"
#include "SolarCalc.h"

void setUp() {}
void tearDown() {}

void test_default_config_values() {
    DottieConfig cfg = makeDefaultConfig();

    TEST_ASSERT_EQUAL_STRING("Dottie-V2", cfg.apSsid);
    TEST_ASSERT_EQUAL_STRING("", cfg.apPass);
    TEST_ASSERT_EQUAL_STRING("", cfg.staSsid);
    TEST_ASSERT_EQUAL_STRING("", cfg.staPass);
    TEST_ASSERT_EQUAL_STRING(AppVersion::kDefaultOtaManifestUrl, cfg.otaCheckUrl);
    TEST_ASSERT_EQUAL_STRING("", cfg.gifPack);

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayMode::Companion), static_cast<uint8_t>(cfg.mode));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DimMode::Manual), static_cast<uint8_t>(cfg.dimMode));
    TEST_ASSERT_FALSE(cfg.manualNight);
    TEST_ASSERT_EQUAL_UINT8(220, cfg.dayBrightness);
    TEST_ASSERT_EQUAL_UINT8(60, cfg.nightBrightness);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ThemeId::CyberCyan), static_cast<uint8_t>(cfg.theme));
    TEST_ASSERT_EQUAL_HEX32(0x00E5FFu, cfg.customAccentRgb);
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFu, cfg.customEyeRgb);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FaceStyle::Buddy), static_cast<uint8_t>(cfg.faceStyle));
    TEST_ASSERT_EQUAL_UINT8(0, cfg.rotation);
    TEST_ASSERT_EQUAL_UINT16(5, cfg.autoOffMinutes);

    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.45f, cfg.brakeThresholdG);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.40f, cfg.accelThresholdG);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.45f, cfg.cornerThresholdG);
    TEST_ASSERT_FALSE(cfg.flipLon);
    TEST_ASSERT_FALSE(cfg.flipLat);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, cfg.calBaseX);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, cfg.calBaseY);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, cfg.calBaseZ);

    TEST_ASSERT_TRUE(cfg.danceEnabled);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DanceStyle::Equalizer), static_cast<uint8_t>(cfg.danceStyle));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, cfg.micSensitivity);
    TEST_ASSERT_TRUE(cfg.chimeEnabled);
    TEST_ASSERT_EQUAL_UINT16(0, cfg.chimeFreqHz);

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SpeedUnit::Mph), static_cast<uint8_t>(cfg.speedUnit));
    TEST_ASSERT_TRUE(cfg.speedoShowFace);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 96.5f, cfg.highwayThresholdKmh);
    TEST_ASSERT_TRUE(cfg.buzzerEnabled);
}

void test_sanitize_clamps_unsafe_values() {
    DottieConfig cfg = makeDefaultConfig();

    cfg.dayBrightness = 0;
    cfg.nightBrightness = 0;
    cfg.brakeThresholdG = 0.0f;
    cfg.accelThresholdG = 9.0f;
    cfg.cornerThresholdG = -1.0f;
    cfg.rotation = 7;
    cfg.autoOffMinutes = 999;
    std::memset(cfg.apSsid, 'A', sizeof(cfg.apSsid));
    cfg.apSsid[0] = '\0';
    std::memset(cfg.staSsid, 'B', sizeof(cfg.staSsid));  // unterminated buffer
    cfg.theme = static_cast<ThemeId>(99);
    cfg.customAccentRgb = 0x12345678u;
    cfg.customEyeRgb = 0xFFABCDEFu;
    cfg.faceStyle = static_cast<FaceStyle>(99);
    cfg.mode = static_cast<DisplayMode>(99);
    cfg.dimMode = static_cast<DimMode>(99);
    cfg.speedUnit = static_cast<SpeedUnit>(99);
    cfg.micSensitivity = 10.0f;
    cfg.danceStyle = static_cast<DanceStyle>(99);
    cfg.chimeFreqHz = 500;
    cfg.highwayThresholdKmh = 5.0f;
    cfg.calBaseZ = std::numeric_limits<float>::quiet_NaN();

    sanitizeConfig(cfg);

    TEST_ASSERT_TRUE(cfg.dayBrightness >= 15);
    TEST_ASSERT_TRUE(cfg.nightBrightness >= 5);
    TEST_ASSERT_TRUE(cfg.brakeThresholdG >= 0.15f);
    TEST_ASSERT_TRUE(cfg.accelThresholdG <= 2.5f);
    TEST_ASSERT_TRUE(cfg.cornerThresholdG >= 0.15f && cfg.cornerThresholdG <= 2.5f);
    TEST_ASSERT_TRUE(cfg.rotation <= 3);
    TEST_ASSERT_EQUAL_UINT16(60, cfg.autoOffMinutes);
    TEST_ASSERT_EQUAL_STRING("Dottie-V2", cfg.apSsid);
    TEST_ASSERT_EQUAL_CHAR('\0', cfg.staSsid[sizeof(cfg.staSsid) - 1]);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ThemeId::CyberCyan), static_cast<uint8_t>(cfg.theme));
    TEST_ASSERT_EQUAL_HEX32(0x345678u, cfg.customAccentRgb);
    TEST_ASSERT_EQUAL_HEX32(0xABCDEFu, cfg.customEyeRgb);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FaceStyle::Buddy), static_cast<uint8_t>(cfg.faceStyle));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DisplayMode::Companion), static_cast<uint8_t>(cfg.mode));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DanceStyle::Equalizer), static_cast<uint8_t>(cfg.danceStyle));

    cfg.autoOffMinutes = 0;
    cfg.theme = ThemeId::Custom;
    cfg.faceStyle = FaceStyle::CustomGif;
    cfg.danceStyle = DanceStyle::Random;
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_UINT16(0, cfg.autoOffMinutes);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ThemeId::Custom), static_cast<uint8_t>(cfg.theme));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FaceStyle::CustomGif), static_cast<uint8_t>(cfg.faceStyle));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DanceStyle::Random), static_cast<uint8_t>(cfg.danceStyle));

    uint32_t parsed = 0;
    TEST_ASSERT_TRUE(parseHexRgb("#ff8800", parsed));
    TEST_ASSERT_EQUAL_HEX32(0xFF8800u, parsed);
    TEST_ASSERT_TRUE(parseHexRgb("00e5ff", parsed));
    TEST_ASSERT_EQUAL_HEX32(0x00E5FFu, parsed);
    TEST_ASSERT_FALSE(parseHexRgb("#12345", parsed));
    TEST_ASSERT_FALSE(parseHexRgb("xyz123", parsed));
    char hexOut[8];
    formatHexRgb(0x12AB34u, hexOut, sizeof(hexOut));
    TEST_ASSERT_EQUAL_STRING("#12AB34", hexOut);

    cfg.faceStyle = FaceStyle::Buddy;
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FaceStyle::Buddy), static_cast<uint8_t>(cfg.faceStyle));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(DimMode::Manual), static_cast<uint8_t>(cfg.dimMode));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SpeedUnit::Mph), static_cast<uint8_t>(cfg.speedUnit));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 3.0f, cfg.micSensitivity);
    TEST_ASSERT_EQUAL_UINT16(0, cfg.chimeFreqHz);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 30.0f, cfg.highwayThresholdKmh);

    cfg.chimeFreqHz = 1250;
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_UINT16(1250, cfg.chimeFreqHz);
    TEST_ASSERT_TRUE(std::isfinite(cfg.calBaseZ));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, cfg.calBaseZ);
}

void test_solar_noon_is_day_and_midnight_is_night() {
    // New York (40.71, -74.00) on 2026-06-21
    // 17:00 UTC is ~1:00 PM EDT (day)
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2026, 6, 21, 17, 0, 40.71, -74.00, true));
    // 04:00 UTC is ~midnight EDT (night)
    TEST_ASSERT_TRUE(SolarCalc::isNightUtc(2026, 6, 21, 4, 0, 40.71, -74.00, true));
}

void test_solar_unfixed_or_invalid_date_defaults_to_day() {
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2026, 6, 21, 4, 0, 40.71, -74.00, false));
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2000, 6, 21, 4, 0, 40.71, -74.00, true));
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2026, 6, 21, 4, 0, 95.0, -74.00, true));
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2026, 6, 21, 4, 0, 40.71, -185.0, true));
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2026, 13, 21, 4, 0, 40.71, -74.00, true));
}

void test_gif_slot_validation_and_mapping() {
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("idle"));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("dance"));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("scared"));
    TEST_ASSERT_EQUAL_UINT32(12u, static_cast<uint32_t>(GifSlot::kSlotCount));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("surprised"));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("chime"));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("dance2"));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("dance3"));
    TEST_ASSERT_FALSE(GifSlot::isValidSlotName(nullptr));
    TEST_ASSERT_FALSE(GifSlot::isValidSlotName("../etc"));
    TEST_ASSERT_FALSE(GifSlot::isValidSlotName("unknown"));

    const uint8_t gif89[] = {'G', 'I', 'F', '8', '9', 'a', 1, 0};
    const uint8_t gif87[] = {'G', 'I', 'F', '8', '7', 'a'};
    const uint8_t png[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A};
    TEST_ASSERT_TRUE(GifSlot::isValidGifHeader(gif89, sizeof(gif89)));
    TEST_ASSERT_TRUE(GifSlot::isValidGifHeader(gif87, sizeof(gif87)));
    TEST_ASSERT_FALSE(GifSlot::isValidGifHeader(png, sizeof(png)));
    TEST_ASSERT_FALSE(GifSlot::isValidGifHeader(gif89, 5));

    TEST_ASSERT_EQUAL_STRING("brake", GifSlot::primarySlotFor(ReactionState::HardBrake, IdleMood::Happy));
    TEST_ASSERT_EQUAL_STRING("scared", GifSlot::primarySlotFor(ReactionState::Scared, IdleMood::Happy));
    TEST_ASSERT_EQUAL_STRING("surprised", GifSlot::primarySlotFor(ReactionState::Surprised, IdleMood::Happy));
    TEST_ASSERT_EQUAL_STRING("chime", GifSlot::primarySlotFor(ReactionState::ChimeParked, IdleMood::Happy));
    TEST_ASSERT_EQUAL_STRING("chime", GifSlot::primarySlotFor(ReactionState::ChimeDriving, IdleMood::Happy));
    TEST_ASSERT_EQUAL_STRING("accel", GifSlot::primarySlotFor(ReactionState::HardAccel, IdleMood::Chill));
    TEST_ASSERT_EQUAL_STRING("accel", GifSlot::primarySlotFor(ReactionState::HighSpeed, IdleMood::Chill));
    TEST_ASSERT_EQUAL_STRING("corner", GifSlot::primarySlotFor(ReactionState::HardCornerLeft, IdleMood::Chill));
    TEST_ASSERT_EQUAL_STRING("dance", GifSlot::primarySlotFor(ReactionState::Dancing, IdleMood::Chill));
    TEST_ASSERT_EQUAL_STRING("dance", GifSlot::primarySlotFor(ReactionState::Dancing, IdleMood::Chill, 0u));
    TEST_ASSERT_EQUAL_STRING("dance2", GifSlot::primarySlotFor(ReactionState::Dancing, IdleMood::Chill, 1u));
    TEST_ASSERT_EQUAL_STRING("dance3", GifSlot::primarySlotFor(ReactionState::Dancing, IdleMood::Chill, 2u));
    TEST_ASSERT_EQUAL_STRING("happy", GifSlot::primarySlotFor(ReactionState::Idle, IdleMood::Happy));
    TEST_ASSERT_EQUAL_STRING("sleepy", GifSlot::primarySlotFor(ReactionState::Idle, IdleMood::Sleepy));
    TEST_ASSERT_EQUAL_STRING("sleepy", GifSlot::primarySlotFor(ReactionState::Sleepy, IdleMood::Chill));
    TEST_ASSERT_EQUAL_STRING("idle", GifSlot::primarySlotFor(ReactionState::Idle, IdleMood::Curious));
    TEST_ASSERT_TRUE(GifSlot::isValidSlotName("sleepy"));

    char path[64];
    GifSlot::formatGifPath("brake", path, sizeof(path));
    TEST_ASSERT_EQUAL_STRING("/gifs/brake.gif", path);

    TEST_ASSERT_TRUE(GifSlot::isValidPackId("neon-pulse"));
    TEST_ASSERT_TRUE(GifSlot::isValidPackId("pack_01"));
    TEST_ASSERT_FALSE(GifSlot::isValidPackId("../bad"));
    TEST_ASSERT_FALSE(GifSlot::isValidPackId("BadCase"));
    TEST_ASSERT_FALSE(GifSlot::isValidPackId("has space"));

    TEST_ASSERT_TRUE(GifSlot::isValidPackRev("a3f91c04"));
    TEST_ASSERT_FALSE(GifSlot::isValidPackRev(nullptr));
    TEST_ASSERT_FALSE(GifSlot::isValidPackRev(""));
    TEST_ASSERT_FALSE(GifSlot::isValidPackRev("ABCDEF12"));
    TEST_ASSERT_FALSE(GifSlot::isValidPackRev("../1234"));
    TEST_ASSERT_FALSE(GifSlot::isValidPackRev("0123456789abcdef0"));

    GifSlot::formatPackGifPath("neon-pulse", "idle", path, sizeof(path));
    TEST_ASSERT_EQUAL_STRING("/gifs/neon-pulse/idle.gif", path);
    GifSlot::formatPackGifPath("chibi-dottie", "dance2", path, sizeof(path));
    TEST_ASSERT_EQUAL_STRING("/gifs/chibi-dottie/dance2.gif", path);
    GifSlot::formatPackGifPath("", "idle", path, sizeof(path));
    TEST_ASSERT_EQUAL_STRING("/gifs/idle.gif", path);
}

void test_auto_sleep_tracker_timeout_wake_and_rollover() {
    AutoSleepTracker tracker;
    SensorSnapshot snap{};

    tracker.reset(1000u);
    TEST_ASSERT_FALSE(tracker.update(snap, 0u, 900000u));  // disabled when 0

    // Stillness for 5 min (300000 ms) triggers sleep
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 300999u));
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 301000u));

    // IMU motion wakes immediately and resets timer
    snap.imuPresent = true;
    snap.lonG = 0.12f;
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 302000u));
    snap.lonG = 0.0f;
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 601999u));
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 602000u));

    // Explicit notifyActivity wakes immediately
    tracker.notifyActivity(605000u);
    TEST_ASSERT_FALSE(tracker.isScreenOff());

    // Unconfirmed ambient mic noise alone does NOT keep screen awake
    snap.micPresent = true;
    snap.musicActive = false;
    snap.micLevel = 0.90f;
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 905000u));
    snap.micPresent = false;
    snap.micLevel = 0.0f;

    // GPS speed >= 3 km/h wakes immediately
    snap.gpsFix = true;
    snap.speedKmh = 5.0f;
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 906000u));
    snap.gpsFix = false;
    snap.speedKmh = 0.0f;

    // Rollover across uint32_t max
    tracker.reset(0xFFFFFF00u);
    TEST_ASSERT_FALSE(tracker.update(snap, 1u, 100u));       // ~356 ms elapsed
    TEST_ASSERT_TRUE(tracker.update(snap, 1u, 60000u));      // > 60000 ms elapsed
}

void test_ota_manifest_semver_and_url_validation() {
    TEST_ASSERT_EQUAL_INT(-1, OtaManifest::compareSemver("0.5.0", "0.5.1"));
    TEST_ASSERT_EQUAL_INT(1, OtaManifest::compareSemver("v1.0.0", "0.9.9"));
    TEST_ASSERT_EQUAL_INT(0, OtaManifest::compareSemver("v0.5.0", "0.5.0"));
    TEST_ASSERT_EQUAL_INT(1, OtaManifest::compareSemver("0.10.0", "0.9.0"));

    TEST_ASSERT_TRUE(OtaManifest::isSafeHttpUrl("https://github.com/ETPN/Dottie/releases/latest/download/manifest.json"));
    TEST_ASSERT_TRUE(OtaManifest::isSafeHttpUrl("http://192.168.4.2/dottie.bin"));
    TEST_ASSERT_FALSE(OtaManifest::isSafeHttpUrl("ftp://example.com/a.bin"));
    TEST_ASSERT_FALSE(OtaManifest::isSafeHttpUrl("https://bad url.com/a.bin"));
}

void test_ap_passphrase_validation() {
    TEST_ASSERT_TRUE(isValidApPassphrase(nullptr));
    TEST_ASSERT_TRUE(isValidApPassphrase(""));
    TEST_ASSERT_FALSE(isValidApPassphrase("1234567"));
    TEST_ASSERT_TRUE(isValidApPassphrase("12345678"));
    TEST_ASSERT_TRUE(isValidApPassphrase("Dottie Car! 2026"));

    char max63[64];
    std::memset(max63, 'A', 63);
    max63[63] = '\0';
    TEST_ASSERT_TRUE(isValidApPassphrase(max63));

    char tooLong64[65];
    std::memset(tooLong64, 'A', 64);
    tooLong64[64] = '\0';
    TEST_ASSERT_FALSE(isValidApPassphrase(tooLong64));

    TEST_ASSERT_FALSE(isValidApPassphrase("abcde\tfg"));
    TEST_ASSERT_FALSE(isValidApPassphrase("abcd\nefgh"));
    TEST_ASSERT_FALSE(isValidApPassphrase("abcd\x7F" "fgh"));
    TEST_ASSERT_FALSE(isValidApPassphrase("passw\xC3\xB6rd"));

    DottieConfig cfg = makeDefaultConfig();
    std::strcpy(cfg.apPass, "bad\xC3\xB6pass");
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_STRING("", cfg.apPass);

    std::strcpy(cfg.apPass, "DottiePass123!");
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_STRING("DottiePass123!", cfg.apPass);
}

void test_config_exact_clamps_gifpack_and_nan() {
    DottieConfig cfg = makeDefaultConfig();
    cfg.dayBrightness = 255;
    cfg.nightBrightness = 255;
    cfg.brakeThresholdG = std::numeric_limits<float>::quiet_NaN();
    cfg.accelThresholdG = std::numeric_limits<float>::infinity();
    cfg.cornerThresholdG = 0.01f;
    cfg.micSensitivity = std::numeric_limits<float>::quiet_NaN();
    cfg.highwayThresholdKmh = 999.0f;
    cfg.calBaseX = std::numeric_limits<float>::quiet_NaN();
    cfg.calBaseY = std::numeric_limits<float>::quiet_NaN();
    std::strcpy(cfg.gifPack, "../bad");
    sanitizeConfig(cfg);

    TEST_ASSERT_EQUAL_UINT8(255, cfg.dayBrightness);
    TEST_ASSERT_EQUAL_UINT8(255, cfg.nightBrightness);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.45f, cfg.brakeThresholdG);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.40f, cfg.accelThresholdG);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.15f, cfg.cornerThresholdG);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, cfg.micSensitivity);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 250.0f, cfg.highwayThresholdKmh);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, cfg.calBaseX);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, cfg.calBaseY);
    TEST_ASSERT_EQUAL_STRING("", cfg.gifPack);

    std::strcpy(cfg.gifPack, "neon-pulse");
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_STRING("neon-pulse", cfg.gifPack);
}

void test_solar_hemispheres_leap_day_and_sunrise_sunset() {
    // Sydney (-33.87, +151.21) on leap day 2028-02-29: 02:00 UTC (~1:00 PM AEDT) is day, 14:00 UTC is night
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2028, 2, 29, 2, 0, -33.87, 151.21, true));
    TEST_ASSERT_TRUE(SolarCalc::isNightUtc(2028, 2, 29, 14, 0, -33.87, 151.21, true));

    // Equator/prime meridian (0, 0) on equinox 2026-03-20: 12:00 UTC is noon (day), 00:00 UTC is midnight (night)
    TEST_ASSERT_FALSE(SolarCalc::isNightUtc(2026, 3, 20, 12, 0, 0.0, 0.0, true));
    TEST_ASSERT_TRUE(SolarCalc::isNightUtc(2026, 3, 20, 0, 0, 0.0, 0.0, true));
}

void test_auto_sleep_rollover_stays_asleep() {
    AutoSleepTracker tracker;
    SensorSnapshot snap{};
    tracker.reset(0xFFFFFF00u);
    TEST_ASSERT_TRUE(tracker.update(snap, 1u, 60000u));
    TEST_ASSERT_TRUE(tracker.isScreenOff());
    // Advancing past another rollover window while still idle must keep screenOff_ true
    TEST_ASSERT_TRUE(tracker.update(snap, 1u, 0xFFFFFF50u));
}

void test_ota_manifest_https_md5_and_esp_image_header() {
    TEST_ASSERT_TRUE(OtaManifest::isSafeHttpsUrl("https://github.com/ETPN/Dottie/releases/download/v0.5.7/dottie-esp32dev.bin"));
    TEST_ASSERT_FALSE(OtaManifest::isSafeHttpsUrl("http://192.168.4.2/dottie.bin"));
    TEST_ASSERT_FALSE(OtaManifest::isSafeHttpsUrl("https://"));

    TEST_ASSERT_TRUE(OtaManifest::isValidMd5Hex("0123456789abcdef0123456789ABCDEF"));
    TEST_ASSERT_FALSE(OtaManifest::isValidMd5Hex("0123456789abcdef"));
    TEST_ASSERT_FALSE(OtaManifest::isValidMd5Hex("zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"));

    uint8_t esp32Hdr[16]{};
    esp32Hdr[0] = 0xE9;
    esp32Hdr[12] = 0x00;
    esp32Hdr[13] = 0x00;
    TEST_ASSERT_TRUE(OtaManifest::isValidEspImageHeader(esp32Hdr, sizeof(esp32Hdr), 0x0000u));
    TEST_ASSERT_FALSE(OtaManifest::isValidEspImageHeader(esp32Hdr, sizeof(esp32Hdr), 0x0009u));

    uint8_t s3Hdr[16]{};
    s3Hdr[0] = 0xE9;
    s3Hdr[12] = 0x09;
    s3Hdr[13] = 0x00;
    TEST_ASSERT_TRUE(OtaManifest::isValidEspImageHeader(s3Hdr, sizeof(s3Hdr), 0x0009u));
    TEST_ASSERT_FALSE(OtaManifest::isValidEspImageHeader(s3Hdr, 13u, 0x0009u));
    s3Hdr[0] = 0x00;
    TEST_ASSERT_FALSE(OtaManifest::isValidEspImageHeader(s3Hdr, sizeof(s3Hdr), 0x0009u));
}

void test_auto_sleep_wakes_on_music_and_chime_respecting_flags() {
    AutoSleepTracker tracker;
    SensorSnapshot snap{};

    tracker.reset(1000u);
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 301000u));  // asleep

    // Music wakes only when wakeOnMusic is true
    snap.musicActive = true;
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 302000u, false, true));
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 302500u, true, true));

    // Timer was reset on wake; stays awake until 5 min after music stops
    snap.musicActive = false;
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 602499u, true, true));
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 602500u, true, true));  // asleep again

    // Chime wakes only when wakeOnChime is true
    snap.chimeActive = true;
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 603000u, true, false));
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 603500u, true, true));

    // Timer was reset on wake; stays awake until 5 min after chime stops
    snap.chimeActive = false;
    TEST_ASSERT_FALSE(tracker.update(snap, 5u, 903499u, true, true));
    TEST_ASSERT_TRUE(tracker.update(snap, 5u, 903500u, true, true));
}

void test_root_ca_bundle_format_and_lookup() {
    TEST_ASSERT_TRUE(kTrustedRootCaBundleLen > 4u);
    const uint16_t numCerts = static_cast<uint16_t>((kTrustedRootCaBundle[0] << 8) | kTrustedRootCaBundle[1]);
    TEST_ASSERT_TRUE(numCerts >= 12u);

    const uint8_t* ptrs[32]{};
    uint16_t nameLens[32]{};
    TEST_ASSERT_TRUE(numCerts <= 32u);

    size_t pos = 2u;
    for (uint16_t i = 0; i < numCerts; ++i) {
        TEST_ASSERT_TRUE(pos + 4u <= kTrustedRootCaBundleLen);
        const uint16_t nameLen = static_cast<uint16_t>((kTrustedRootCaBundle[pos] << 8) | kTrustedRootCaBundle[pos + 1]);
        const uint16_t keyLen = static_cast<uint16_t>((kTrustedRootCaBundle[pos + 2] << 8) | kTrustedRootCaBundle[pos + 3]);
        TEST_ASSERT_TRUE(nameLen > 2u);
        TEST_ASSERT_TRUE(keyLen > 2u);
        TEST_ASSERT_TRUE(pos + 4u + nameLen + keyLen <= kTrustedRootCaBundleLen);

        ptrs[i] = &kTrustedRootCaBundle[pos];
        nameLens[i] = nameLen;

        const uint8_t* subj = &kTrustedRootCaBundle[pos + 4u];
        const uint8_t* spki = &kTrustedRootCaBundle[pos + 4u + nameLen];
        TEST_ASSERT_EQUAL_UINT8(0x30u, subj[0]);
        TEST_ASSERT_EQUAL_UINT8(0x30u, spki[0]);

        if (i > 0u) {
            const uint8_t* prevSubj = ptrs[i - 1u] + 4u;
            const size_t minLen = (nameLens[i - 1u] < nameLen) ? nameLens[i - 1u] : nameLen;
            const int cmp = std::memcmp(prevSubj, subj, minLen);
            TEST_ASSERT_TRUE(cmp < 0 || (cmp == 0 && nameLens[i - 1u] < nameLen));
        }

        pos += 4u + nameLen + keyLen;
    }
    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(kTrustedRootCaBundleLen), static_cast<uint32_t>(pos));

    // Simulate esp_crt_bundle.c binary search for every entry in the bundle
    for (uint16_t target = 0; target < numCerts; ++target) {
        const uint8_t* targetSubj = ptrs[target] + 4u;
        int start = 0;
        int end = static_cast<int>(numCerts) - 1;
        bool found = false;
        while (start <= end) {
            const int middle = (start + end) / 2;
            const uint16_t mLen = static_cast<uint16_t>((ptrs[middle][0] << 8) | ptrs[middle][1]);
            const int cmp = std::memcmp(targetSubj, ptrs[middle] + 4u, mLen);
            if (cmp == 0 && mLen == nameLens[target]) {
                found = true;
                break;
            } else if (cmp < 0) {
                end = middle - 1;
            } else {
                start = middle + 1;
            }
        }
        TEST_ASSERT_TRUE(found);
    }
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_default_config_values);
    RUN_TEST(test_sanitize_clamps_unsafe_values);
    RUN_TEST(test_solar_noon_is_day_and_midnight_is_night);
    RUN_TEST(test_solar_unfixed_or_invalid_date_defaults_to_day);
    RUN_TEST(test_gif_slot_validation_and_mapping);
    RUN_TEST(test_auto_sleep_tracker_timeout_wake_and_rollover);
    RUN_TEST(test_ota_manifest_semver_and_url_validation);
    RUN_TEST(test_ap_passphrase_validation);
    RUN_TEST(test_config_exact_clamps_gifpack_and_nan);
    RUN_TEST(test_solar_hemispheres_leap_day_and_sunrise_sunset);
    RUN_TEST(test_auto_sleep_rollover_stays_asleep);
    RUN_TEST(test_ota_manifest_https_md5_and_esp_image_header);
    RUN_TEST(test_auto_sleep_wakes_on_music_and_chime_respecting_flags);
    RUN_TEST(test_root_ca_bundle_format_and_lookup);
    return UNITY_END();
}
