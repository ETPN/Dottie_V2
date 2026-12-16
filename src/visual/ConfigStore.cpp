#include "ConfigStore.h"

#include <Preferences.h>
#include <cstring>

namespace {

constexpr const char* kNamespace = "dottie";

void copyPrefString(Preferences& prefs, const char* key, char* dst, size_t dstSize) {
    if (dstSize == 0 || !prefs.isKey(key)) {
        return;
    }
    const String val = prefs.getString(key, dst);
    std::strncpy(dst, val.c_str(), dstSize - 1);
    dst[dstSize - 1] = '\0';
}

}  // namespace

bool ConfigStore::load(DottieConfig& cfg) {
    cfg = makeDefaultConfig();

    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        sanitizeConfig(cfg);
        return false;
    }

    copyPrefString(prefs, "apSsid", cfg.apSsid, sizeof(cfg.apSsid));
    copyPrefString(prefs, "apPass", cfg.apPass, sizeof(cfg.apPass));
    copyPrefString(prefs, "staSsid", cfg.staSsid, sizeof(cfg.staSsid));
    copyPrefString(prefs, "staPass", cfg.staPass, sizeof(cfg.staPass));
    copyPrefString(prefs, "otaUrl", cfg.otaCheckUrl, sizeof(cfg.otaCheckUrl));

    cfg.mode = static_cast<DisplayMode>(prefs.getUChar("mode", static_cast<uint8_t>(cfg.mode)));
    cfg.dimMode = static_cast<DimMode>(prefs.getUChar("dimMode", static_cast<uint8_t>(cfg.dimMode)));
    cfg.manualNight = prefs.getBool("manNight", cfg.manualNight);
    cfg.dayBrightness = prefs.getUChar("dayBri", cfg.dayBrightness);
    cfg.nightBrightness = prefs.getUChar("nightBri", cfg.nightBrightness);
    cfg.theme = static_cast<ThemeId>(prefs.getUChar("theme", static_cast<uint8_t>(cfg.theme)));
    cfg.customAccentRgb = prefs.getUInt("cusAcc", cfg.customAccentRgb);
    cfg.customEyeRgb = prefs.getUInt("cusEye", cfg.customEyeRgb);
    cfg.faceStyle = static_cast<FaceStyle>(prefs.getUChar("faceSty", static_cast<uint8_t>(cfg.faceStyle)));
    copyPrefString(prefs, "gifPack", cfg.gifPack, sizeof(cfg.gifPack));
    cfg.rotation = prefs.getUChar("rot", cfg.rotation);
    cfg.autoOffMinutes = prefs.getUShort("autoOff", cfg.autoOffMinutes);

    cfg.brakeThresholdG = prefs.getFloat("brkThr", cfg.brakeThresholdG);
    cfg.accelThresholdG = prefs.getFloat("accThr", cfg.accelThresholdG);
    cfg.cornerThresholdG = prefs.getFloat("crnThr", cfg.cornerThresholdG);
    cfg.flipLon = prefs.getBool("flipLon", cfg.flipLon);
    cfg.flipLat = prefs.getBool("flipLat", cfg.flipLat);
    cfg.calBaseX = prefs.getFloat("calX", cfg.calBaseX);
    cfg.calBaseY = prefs.getFloat("calY", cfg.calBaseY);
    cfg.calBaseZ = prefs.getFloat("calZ", cfg.calBaseZ);

    cfg.danceEnabled = prefs.getBool("danceEn", cfg.danceEnabled);
    cfg.danceStyle = static_cast<DanceStyle>(prefs.getUChar("danceSty", static_cast<uint8_t>(cfg.danceStyle)));
    cfg.micSensitivity = prefs.getFloat("micSens", cfg.micSensitivity);
    cfg.chimeEnabled = prefs.getBool("chimeEn", cfg.chimeEnabled);
    cfg.chimeFreqHz = prefs.getUShort("chimeHz", cfg.chimeFreqHz);

    cfg.speedUnit = static_cast<SpeedUnit>(prefs.getUChar("spdUnit", static_cast<uint8_t>(cfg.speedUnit)));
    cfg.speedoShowFace = prefs.getBool("spdFace", cfg.speedoShowFace);
    cfg.highwayThresholdKmh = prefs.getFloat("hwyThr", cfg.highwayThresholdKmh);
    cfg.buzzerEnabled = prefs.getBool("buzEn", cfg.buzzerEnabled);

    cfg.wantedPid = prefs.getUChar("wantPid", cfg.wantedPid);
    cfg.tankCapacityL = prefs.getFloat("tankL", cfg.tankCapacityL);
    copyPrefString(prefs, "btName", cfg.btName, sizeof(cfg.btName));
    copyPrefString(prefs, "btMac", cfg.btMac, sizeof(cfg.btMac));
    copyPrefString(prefs, "btPin", cfg.btPin, sizeof(cfg.btPin));

    prefs.end();
    sanitizeConfig(cfg);
    return true;
}

bool ConfigStore::save(const DottieConfig& cfg) {
    DottieConfig clean = cfg;
    sanitizeConfig(clean);

    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }

    bool ok = true;
    auto putStr = [&](const char* key, const char* val) {
        if (val == nullptr || val[0] == '\0') {
            prefs.putString(key, "");
            return;
        }
        if (prefs.putString(key, val) == 0u) {
            ok = false;
        }
    };

    putStr("apSsid", clean.apSsid);
    putStr("apPass", clean.apPass);
    putStr("staSsid", clean.staSsid);
    putStr("staPass", clean.staPass);
    putStr("otaUrl", clean.otaCheckUrl);

    ok &= (prefs.putUChar("mode", static_cast<uint8_t>(clean.mode)) > 0u);
    ok &= (prefs.putUChar("dimMode", static_cast<uint8_t>(clean.dimMode)) > 0u);
    ok &= (prefs.putBool("manNight", clean.manualNight) > 0u);
    ok &= (prefs.putUChar("dayBri", clean.dayBrightness) > 0u);
    ok &= (prefs.putUChar("nightBri", clean.nightBrightness) > 0u);
    ok &= (prefs.putUChar("theme", static_cast<uint8_t>(clean.theme)) > 0u);
    ok &= (prefs.putUInt("cusAcc", clean.customAccentRgb) > 0u);
    ok &= (prefs.putUInt("cusEye", clean.customEyeRgb) > 0u);
    ok &= (prefs.putUChar("faceSty", static_cast<uint8_t>(clean.faceStyle)) > 0u);
    putStr("gifPack", clean.gifPack);
    ok &= (prefs.putUChar("rot", clean.rotation) > 0u);
    ok &= (prefs.putUShort("autoOff", clean.autoOffMinutes) > 0u);

    ok &= (prefs.putFloat("brkThr", clean.brakeThresholdG) > 0u);
    ok &= (prefs.putFloat("accThr", clean.accelThresholdG) > 0u);
    ok &= (prefs.putFloat("crnThr", clean.cornerThresholdG) > 0u);
    ok &= (prefs.putBool("flipLon", clean.flipLon) > 0u);
    ok &= (prefs.putBool("flipLat", clean.flipLat) > 0u);
    ok &= (prefs.putFloat("calX", clean.calBaseX) > 0u);
    ok &= (prefs.putFloat("calY", clean.calBaseY) > 0u);
    ok &= (prefs.putFloat("calZ", clean.calBaseZ) > 0u);

    ok &= (prefs.putBool("danceEn", clean.danceEnabled) > 0u);
    ok &= (prefs.putUChar("danceSty", static_cast<uint8_t>(clean.danceStyle)) > 0u);
    ok &= (prefs.putFloat("micSens", clean.micSensitivity) > 0u);
    ok &= (prefs.putBool("chimeEn", clean.chimeEnabled) > 0u);
    ok &= (prefs.putUShort("chimeHz", clean.chimeFreqHz) > 0u);

    ok &= (prefs.putUChar("spdUnit", static_cast<uint8_t>(clean.speedUnit)) > 0u);
    ok &= (prefs.putBool("spdFace", clean.speedoShowFace) > 0u);
    ok &= (prefs.putFloat("hwyThr", clean.highwayThresholdKmh) > 0u);
    ok &= (prefs.putBool("buzEn", clean.buzzerEnabled) > 0u);

    ok &= (prefs.putUChar("wantPid", clean.wantedPid) > 0u);
    ok &= (prefs.putFloat("tankL", clean.tankCapacityL) > 0u);
    putStr("btName", clean.btName);
    putStr("btMac", clean.btMac);
    putStr("btPin", clean.btPin);

    prefs.end();
    return ok;
}

void ConfigStore::resetDefaults(DottieConfig& cfg) {
    cfg = makeDefaultConfig();
    sanitizeConfig(cfg);
    save(cfg);
}
