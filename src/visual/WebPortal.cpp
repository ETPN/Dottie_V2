#include "WebPortal.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <cstring>
#include <memory>

#ifdef DOTTIE_BOARD_S3_185
#include "BoardS3_185.h"
#endif
#include "AppVersion.h"
#include "GifSlot.h"
#include "OtaManifest.h"
#include "PidCatalog.h"
#include "RootCaBundle.h"
#include "WebUiHtml.h"

namespace {

#ifdef DOTTIE_BOARD_S3_185
constexpr uint16_t kExpectedChipId = 0x0009u;
#else
constexpr uint16_t kExpectedChipId = 0x0000u;
#endif
constexpr size_t kMaxGifUploadBytes = 153600u;
constexpr size_t kMaxJsonFetchBytes = 16384u;

void copyJsonString(JsonVariantConst src, char* dst, size_t dstSize) {
    if (dstSize == 0 || src.isNull()) {
        return;
    }
    const char* s = src.as<const char*>();
    if (s == nullptr) {
        return;
    }
    std::strncpy(dst, s, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

bool openHttpsGet(WiFiClientSecure& tlsClient, HTTPClient& http, const char* url, uint16_t timeoutMs) {
    if (!OtaManifest::isSafeHttpsUrl(url)) {
        return false;
    }
    tlsClient.setCACertBundle(kTrustedRootCaBundle);
    tlsClient.setHandshakeTimeout(10);
    http.setConnectTimeout(timeoutMs);
    http.setTimeout(timeoutMs);
    http.setReuse(false);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    return http.begin(tlsClient, url);
}

bool extractHttpsHost(const char* url, char* outHost, size_t outSize) {
    if (url == nullptr || outHost == nullptr || outSize == 0u) {
        return false;
    }
    const char* p = url;
    if (std::strncmp(p, "https://", 8) == 0) {
        p += 8;
    } else if (std::strncmp(p, "http://", 7) == 0) {
        p += 7;
    }
    size_t len = 0u;
    while (p[len] != '\0' && p[len] != '/' && p[len] != ':' && p[len] != '?') {
        ++len;
    }
    if (len == 0u || len >= outSize) {
        outHost[0] = '\0';
        return false;
    }
    std::memcpy(outHost, p, len);
    outHost[len] = '\0';
    return true;
}

String formatHttpsError(int code, WiFiClientSecure& tlsClient, const char* url) {
    if (code > 0) {
        return String("HTTP ") + code;
    }
    char tlsBuf[96]{};
    const int tlsErr = tlsClient.lastError(tlsBuf, sizeof(tlsBuf));
    char heapBuf[32];
    std::snprintf(heapBuf, sizeof(heapBuf), " [heap %uk/%uk]",
                  static_cast<unsigned>(ESP.getFreeHeap() / 1024u),
                  static_cast<unsigned>(ESP.getMaxAllocHeap() / 1024u));
    if (tlsErr == -1) {
        return String("TCP connect timed out/refused") + heapBuf;
    }
    if (tlsErr != 0) {
        return String("TLS err (") + tlsErr + "): " + tlsBuf + heapBuf;
    }
    if (static_cast<uint32_t>(WiFi.localIP()) == 0u) {
        return String("STA Wi-Fi has no IP yet") + heapBuf;
    }
    char host[96]{};
    if (extractHttpsHost(url, host, sizeof(host))) {
        IPAddress ip;
        if (!WiFi.hostByName(host, ip)) {
            return String("DNS lookup failed (check hotspot/router internet)") + heapBuf;
        }
    }
    return HTTPClient::errorToString(code) + heapBuf;
}

bool readBoundedResponse(HTTPClient& http, String& out, size_t maxBytes = kMaxJsonFetchBytes) {
    out = "";
    WiFiClient* stream = http.getStreamPtr();
    if (stream == nullptr) {
        return false;
    }
    const int contentLen = http.getSize();
    if (contentLen > static_cast<int>(maxBytes)) {
        return false;
    }
    out.reserve(contentLen > 0 ? static_cast<size_t>(contentLen) : 2048u);
    int remaining = contentLen;
    uint8_t buf[512];
    uint32_t lastDataMs = millis();
    while ((http.connected() || stream->available() > 0) && (remaining > 0 || remaining == -1)) {
        const size_t avail = static_cast<size_t>(stream->available());
        if (avail > 0u) {
            const size_t toRead = std::min(avail, sizeof(buf));
            const int n = stream->readBytes(buf, toRead);
            if (n > 0) {
                lastDataMs = millis();
                if (out.length() + static_cast<size_t>(n) > maxBytes) {
                    return false;
                }
                out.concat(reinterpret_cast<const char*>(buf), static_cast<unsigned int>(n));
                if (remaining > 0) {
                    remaining -= n;
                }
                yield();
            }
        } else {
            if (static_cast<uint32_t>(millis() - lastDataMs) > 6000u) {
                return false;
            }
            delay(2);
        }
    }
    return (contentLen <= 0 || remaining == 0);
}

String extractOriginHost(String val) {
    val.trim();
    if (val.startsWith("http://")) {
        val = val.substring(7);
    } else if (val.startsWith("https://")) {
        val = val.substring(8);
    }
    const int slash = val.indexOf('/');
    if (slash >= 0) {
        val = val.substring(0, slash);
    }
    if (val.endsWith(":80")) {
        val = val.substring(0, val.length() - 3);
    }
    val.toLowerCase();
    return val;
}

bool hasTlsHeap() {
    return (ESP.getMaxAllocHeap() >= 20000u) && (ESP.getFreeHeap() >= 44000u);
}

bool fetchHttpsString(const char* url, uint16_t timeoutMs, size_t maxBytes, String& outBody,
                      int& outCode, String& outErr) {
    outBody = "";
    outCode = 0;
    outErr = "";
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt > 0) {
            delay(250);
        }
        WiFiClientSecure tlsClient;
        HTTPClient http;
        if (!openHttpsGet(tlsClient, http, url, timeoutMs)) {
            outErr = "Invalid HTTPS URL.";
            return false;
        }
        outCode = http.GET();
        if (outCode == HTTP_CODE_OK) {
            const bool bodyOk = readBoundedResponse(http, outBody, maxBytes);
            http.end();
            tlsClient.stop();
            if (!bodyOk) {
                outErr = "Response too large or timed out.";
                return false;
            }
            return true;
        }
        char tlsBuf[8]{};
        const int tlsErr = (outCode < 0) ? tlsClient.lastError(tlsBuf, sizeof(tlsBuf)) : 0;
        outErr = formatHttpsError(outCode, tlsClient, url);
        http.end();
        tlsClient.stop();
        if (outCode > 0 || (tlsErr != 0 && tlsErr != -1)) {
            return false;
        }
    }
    return false;
}

bool isPackInstalled(fs::FS* fs, const char* packId) {
    if (fs == nullptr || !GifSlot::isValidPackId(packId)) {
        return false;
    }
    char dirPath[40];
    std::snprintf(dirPath, sizeof(dirPath), "/gifs/%s", packId);
    return fs->exists(dirPath);
}

void readPackRev(fs::FS* fs, const char* packId, char* outRev, size_t outSize) {
    if (outRev == nullptr || outSize == 0u) {
        return;
    }
    outRev[0] = '\0';
    if (fs == nullptr || !GifSlot::isValidPackId(packId)) {
        return;
    }
    char revPath[48];
    std::snprintf(revPath, sizeof(revPath), "/gifs/%s/.rev", packId);
    if (!fs->exists(revPath)) {
        return;
    }
    fs::File f = fs->open(revPath, "r");
    if (!f) {
        return;
    }
    const size_t n = f.readBytes(outRev, outSize - 1u);
    f.close();
    outRev[n] = '\0';
    size_t len = n;
    while (len > 0u && (outRev[len - 1u] == '\n' || outRev[len - 1u] == '\r' ||
                        outRev[len - 1u] == ' ' || outRev[len - 1u] == '\t')) {
        outRev[--len] = '\0';
    }
    if (!GifSlot::isValidPackRev(outRev)) {
        outRev[0] = '\0';
    }
}

void writePackRev(fs::FS* fs, const char* packId, const char* rev) {
    if (fs == nullptr || !GifSlot::isValidPackId(packId) || !GifSlot::isValidPackRev(rev)) {
        return;
    }
    char revPath[48];
    std::snprintf(revPath, sizeof(revPath), "/gifs/%s/.rev", packId);
    fs::File f = fs->open(revPath, "w");
    if (f) {
        f.print(rev);
        f.close();
    }
}

}  // namespace

void WebPortal::begin(DottieConfig& cfg, ConfigStore& store, SensorHub& sensors, BuzzerAudio& buzzer,
                      GifPlayer& gifPlayer, ObdLink* obdLink) {
    cfg_ = &cfg;
    store_ = &store;
    sensors_ = &sensors;
    buzzer_ = &buzzer;
    gifPlayer_ = &gifPlayer;
    obdLink_ = obdLink;

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    const bool hasSta = (cfg_->staSsid[0] != '\0');
    WiFi.mode(hasSta ? WIFI_AP_STA : WIFI_AP);
#ifndef DOTTIE_BOARD_S3_185
    WiFi.setTxPower(WIFI_POWER_17dBm);
#endif
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    const char* apPass = (cfg_->apPass[0] != '\0') ? cfg_->apPass : nullptr;
    WiFi.softAP(cfg_->apSsid, apPass);

    WiFi.onEvent([this](WiFiEvent_t, WiFiEventInfo_t) {
        mdnsReinitPending_.store(true, std::memory_order_release);
    }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    WiFi.onEvent([this](WiFiEvent_t, WiFiEventInfo_t) {
        staDisconnectedEvent_.store(true, std::memory_order_release);
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

    if (hasSta) {
        const char* staPass = (cfg_->staPass[0] != '\0') ? cfg_->staPass : nullptr;
        WiFi.begin(cfg_->staSsid, staPass);
        lastStaAttemptMs_ = millis();
        staRetryCount_ = 0;
    }

    restartMdns();

    static const char* kHdrKeys[] = {"Origin", "Host", "Content-Type"};
    server_.collectHeaders(kHdrKeys, 3);

    server_.on("/", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/api/status", HTTP_GET, [this]() { handleGetStatus(); });
    server_.on("/api/obd", HTTP_GET, [this]() { handleGetObd(); });
    server_.on("/api/obd/clear", HTTP_POST, [this]() { handlePostObdClear(); });
    server_.on("/api/obd/scan", HTTP_POST, [this]() { handlePostObdScan(); });
    server_.on("/api/obd/reconnect", HTTP_POST, [this]() { handlePostObdReconnect(); });
    server_.on("/api/obd/reset_trip", HTTP_POST, [this]() { handlePostObdResetTrip(); });
    server_.on("/api/config", HTTP_GET, [this]() { handleGetConfig(); });
    server_.on("/api/config", HTTP_POST, [this]() { handlePostConfig(); });
    server_.on("/api/calibrate", HTTP_POST, [this]() { handleCalibrate(); });
    server_.on("/api/simulate", HTTP_POST, [this]() { handleSimulate(); });
    server_.on("/api/chime/learn", HTTP_POST, [this]() { handleChimeLearn(); });
    server_.on("/api/ota", HTTP_POST, [this]() { handleOtaFinish(); }, [this]() { handleOtaUpload(); });
    server_.on("/api/ota/check", HTTP_POST, [this]() { handleOtaCheck(); });
    server_.on("/api/ota/install", HTTP_POST, [this]() { handleOtaRemoteInstall(); });
    server_.on("/api/gifs", HTTP_GET, [this]() { handleGetGifs(); });
    server_.on("/api/gifs/upload", HTTP_POST, [this]() { handleGifUploadFinish(); }, [this]() { handleGifUpload(); });
    server_.on("/api/gifs/delete", HTTP_POST, [this]() { handleGifDelete(); });
    server_.on("/api/packs/list", HTTP_POST, [this]() { handlePacksList(); });
    server_.on("/api/packs/preview", HTTP_GET, [this]() { handlePacksPreview(); });
    server_.on("/api/packs/install", HTTP_POST, [this]() { handlePacksInstall(); });
    server_.on("/api/packs/select", HTTP_POST, [this]() { handlePacksSelect(); });
    server_.on("/api/packs/delete", HTTP_POST, [this]() { handlePacksDelete(); });
    server_.on("/api/wifi/reconnect", HTTP_POST, [this]() { handleWifiReconnect(); });

    server_.begin();
}

void WebPortal::handleClient() {
    server_.handleClient();

    if (staReconnectPending_ && static_cast<int32_t>(millis() - staReconnectAtMs_) >= 0) {
        staReconnectPending_ = false;
        applyStaConnection();
    }

    const bool staUp = (WiFi.status() == WL_CONNECTED);
    const uint32_t curStaIp = staUp ? static_cast<uint32_t>(WiFi.localIP()) : 0u;
    if (mdnsReinitPending_.exchange(false, std::memory_order_acq_rel) ||
        (staUp && curStaIp != 0u && curStaIp != lastStaIpRaw_)) {
        lastStaIpRaw_ = curStaIp;
        restartMdns();
    } else if (!staUp) {
        lastStaIpRaw_ = 0u;
    }

    if (cfg_ != nullptr && cfg_->staSsid[0] != '\0' && !staReconnectPending_ &&
        !otaStarted_ && !gifUploadFile_) {
        if (staUp) {
            staDisconnectedEvent_.store(false, std::memory_order_relaxed);
            staRetryCount_ = 0;
        } else {
            (void)staDisconnectedEvent_.exchange(false, std::memory_order_acq_rel);
            const uint32_t retryIntervalMs =
                (staRetryCount_ == 0u) ? 10000u : ((staRetryCount_ == 1u) ? 20000u : 30000u);
            if (static_cast<uint32_t>(millis() - lastStaAttemptMs_) >= retryIntervalMs) {
                if (staRetryCount_ < 10u) {
                    ++staRetryCount_;
                }
                applyStaConnection();
            }
        }
    }

    if (pendingReboot_ && static_cast<int32_t>(millis() - rebootAtMs_) >= 0) {
        pendingReboot_ = false;
        ESP.restart();
    }
}

void WebPortal::setRuntimeState(const PersonalityOutput& p, bool isNight, uint32_t fps, bool screenOff) {
    runtimePersonality_ = p;
    runtimeIsNight_ = isNight;
    runtimeFps_ = fps;
    runtimeScreenOff_ = screenOff;
}

bool WebPortal::consumeActivity() {
    const bool had = activityFlag_;
    activityFlag_ = false;
    return had;
}

void WebPortal::handleRoot() {
    activityFlag_ = true;
    server_.sendHeader("Cache-Control", "no-store");
    server_.sendHeader("Content-Encoding", "gzip");
    server_.send_P(200, "text/html; charset=utf-8",
                   reinterpret_cast<const char*>(kWebUiHtmlGz), kWebUiHtmlGzLen);
}

bool WebPortal::isAllowedMutationRequest(bool requireJson) {
    if (server_.hasHeader("Origin")) {
        const String origin = server_.header("Origin");
        if (origin.length() > 0 && server_.hasHeader("Host")) {
            const String origHost = extractOriginHost(origin);
            const String reqHost = extractOriginHost(server_.header("Host"));
            if (origHost.length() == 0 || reqHost.length() == 0 || origHost != reqHost) {
                sendJson(403, "{\"ok\":false,\"error\":\"Cross-origin request rejected\"}");
                return false;
            }
        }
    }
    if (requireJson && server_.hasArg("plain") && server_.arg("plain").length() > 0 &&
        server_.hasHeader("Content-Type")) {
        String ct = server_.header("Content-Type");
        ct.toLowerCase();
        if (!ct.startsWith("application/json")) {
            sendJson(415, "{\"ok\":false,\"error\":\"Expected application/json\"}");
            return false;
        }
    }
    return true;
}

void WebPortal::setProgressCallback(ProgressCallback cb) {
    progressCb_ = cb;
}

void WebPortal::reportProgress(const char* title, int pct, const char* detail, bool force) {
    if (progressCb_ == nullptr) {
        return;
    }
    const uint32_t nowMs = millis();
    if (!force && static_cast<uint32_t>(nowMs - lastProgressDrawMs_) < 200u) {
        return;
    }
    lastProgressDrawMs_ = nowMs;
    progressCb_(title, pct, detail);
}

void WebPortal::restartMdns() {
    MDNS.end();
    if (MDNS.begin("dottie-v2")) {
        MDNS.addService("http", "tcp", 80);
        MDNS.addServiceTxt("http", "tcp", "device", "dottie-v2");
        MDNS.addServiceTxt("http", "tcp", "fw", AppVersion::kFirmwareVersion);
        MDNS.addServiceTxt("http", "tcp", "board", AppVersion::kBoardTarget);
    }
}

void WebPortal::sendJson(int code, const String& body) {
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(code, "application/json", body);
}

void WebPortal::sendJson(int code, const char* body) {
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(code, "application/json", body);
}

void WebPortal::handleGetStatus() {
    JsonDocument doc;
    const SensorSnapshot& snap = sensors_->snapshot();

    doc["state"] = static_cast<uint8_t>(runtimePersonality_.state);
    doc["stateName"] = stateName(runtimePersonality_.state);
    doc["mood"] = static_cast<uint8_t>(runtimePersonality_.mood);
    doc["moodName"] = moodName(runtimePersonality_.mood);
    doc["mode"] = static_cast<uint8_t>(cfg_->mode);
    doc["faceStyle"] = static_cast<uint8_t>(cfg_->faceStyle);
    doc["speedoShowFace"] = cfg_->speedoShowFace;
    doc["danceStyle"] = static_cast<uint8_t>(cfg_->danceStyle);
    doc["danceVariant"] = runtimePersonality_.danceVariant;
    doc["gifPack"] = cfg_->gifPack;
    doc["fwVersion"] = AppVersion::kFirmwareVersion;
    doc["boardTarget"] = AppVersion::kBoardTarget;
    doc["isNight"] = runtimeIsNight_;
    doc["screenOff"] = runtimeScreenOff_;
    doc["dimMode"] = static_cast<uint8_t>(cfg_->dimMode);
    doc["manualNight"] = cfg_->manualNight;
    doc["fps"] = runtimeFps_;

    doc["lonG"] = snap.lonG;
    doc["latG"] = snap.latG;
    doc["speedKmh"] = snap.speedKmh;
    doc["micLevel"] = snap.micLevel;
    doc["beatDetected"] = snap.beatDetected;
    doc["musicActive"] = snap.musicActive;
    doc["chimeActive"] = snap.chimeActive;
    doc["chimeFreqHz"] = snap.chimeFreqHz;
    doc["chimeLearning"] = (sensors_ != nullptr) && sensors_->isChimeLearning();

    doc["imuPresent"] = snap.imuPresent;
    doc["imuName"] = (sensors_ != nullptr) ? sensors_->imuName() : "Not Detected";
    doc["gpsPresent"] = snap.gpsPresent;
    doc["micPresent"] = snap.micPresent;
    doc["micSource"] = (sensors_ != nullptr) ? sensors_->micSourceName() : "Not Detected";
    doc["sdPresent"] = (gifPlayer_ != nullptr) && gifPlayer_->isSdActive();
    doc["gifStorage"] = (gifPlayer_ != nullptr) ? gifPlayer_->storageName() : "LittleFS";
#ifdef DOTTIE_BOARD_S3_185
    doc["board"] = BoardS3::boardTag();
#else
    doc["board"] = "ESP32-1.28";
#endif
    doc["simActive"] = snap.simActive;
    doc["gpsFix"] = snap.gpsFix;
    doc["gpsSats"] = snap.gpsSats;

    const bool staConnected = (WiFi.status() == WL_CONNECTED);
    doc["staConnected"] = staConnected;
    doc["staConfigured"] = (cfg_->staSsid[0] != '\0');
    doc["staSsid"] = cfg_->staSsid;
    doc["staIp"] = staConnected ? WiFi.localIP().toString() : "";
    doc["apIp"] = WiFi.softAPIP().toString();
    doc["apSsid"] = cfg_->apSsid;
    doc["mdnsHost"] = "dottie-v2";
    doc["freeHeap"] = ESP.getFreeHeap();

    String out;
    out.reserve(1024);
    serializeJson(doc, out);
    sendJson(200, out);
}

void WebPortal::handleGetConfig() {
    JsonDocument doc;
    doc["apSsid"] = cfg_->apSsid;
    doc["apHasPass"] = (cfg_->apPass[0] != '\0');
    doc["staSsid"] = cfg_->staSsid;
    doc["staHasPass"] = (cfg_->staPass[0] != '\0');
    doc["otaCheckUrl"] = cfg_->otaCheckUrl;
    doc["mode"] = static_cast<uint8_t>(cfg_->mode);
    doc["dimMode"] = static_cast<uint8_t>(cfg_->dimMode);
    doc["manualNight"] = cfg_->manualNight;
    doc["dayBrightness"] = cfg_->dayBrightness;
    doc["nightBrightness"] = cfg_->nightBrightness;
    doc["theme"] = static_cast<uint8_t>(cfg_->theme);
    char hexBuf[8];
    formatHexRgb(cfg_->customAccentRgb, hexBuf, sizeof(hexBuf));
    doc["customAccent"] = hexBuf;
    formatHexRgb(cfg_->customEyeRgb, hexBuf, sizeof(hexBuf));
    doc["customEye"] = hexBuf;
    doc["faceStyle"] = static_cast<uint8_t>(cfg_->faceStyle);
    doc["gifPack"] = cfg_->gifPack;
    doc["rotation"] = cfg_->rotation;
    doc["autoOffMinutes"] = cfg_->autoOffMinutes;
    doc["brakeThresholdG"] = cfg_->brakeThresholdG;
    doc["accelThresholdG"] = cfg_->accelThresholdG;
    doc["cornerThresholdG"] = cfg_->cornerThresholdG;
    doc["flipLon"] = cfg_->flipLon;
    doc["flipLat"] = cfg_->flipLat;
    doc["danceEnabled"] = cfg_->danceEnabled;
    doc["danceStyle"] = static_cast<uint8_t>(cfg_->danceStyle);
    doc["micSensitivity"] = cfg_->micSensitivity;
    doc["chimeEnabled"] = cfg_->chimeEnabled;
    doc["chimeFreqHz"] = cfg_->chimeFreqHz;
    doc["speedUnit"] = static_cast<uint8_t>(cfg_->speedUnit);
    doc["speedoShowFace"] = cfg_->speedoShowFace;
    doc["highwayThresholdKmh"] = cfg_->highwayThresholdKmh;
    doc["buzzerEnabled"] = cfg_->buzzerEnabled;
    doc["wantedPid"] = cfg_->wantedPid;
    doc["tankCapacityL"] = cfg_->tankCapacityL;
    doc["btName"] = cfg_->btName;
    doc["btMac"] = cfg_->btMac;
    doc["btPin"] = cfg_->btPin;

    String out;
    out.reserve(1024);
    serializeJson(doc, out);
    sendJson(200, out);
}

void WebPortal::handlePostConfig() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    if (!server_.hasArg("plain")) {
        sendJson(400, "{\"ok\":false,\"error\":\"Missing JSON body\"}");
        return;
    }

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, server_.arg("plain"));
    if (err) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }

    DottieConfig next = *cfg_;

    if (!doc["apSsid"].isNull()) {
        copyJsonString(doc["apSsid"], next.apSsid, sizeof(next.apSsid));
    }
    if (!doc["apPass"].isNull()) {
        if (!doc["apPass"].is<const char*>()) {
            sendJson(400, "{\"ok\":false,\"error\":\"AP password must be a string\"}");
            return;
        }
        const char* p = doc["apPass"].as<const char*>();
        if (!isValidApPassphrase(p)) {
            sendJson(400, "{\"ok\":false,\"error\":\"AP password must be blank (open) or 8-63 printable ASCII characters.\"}");
            return;
        }
        copyJsonString(doc["apPass"], next.apPass, sizeof(next.apPass));
    }
    if (!doc["staSsid"].isNull()) {
        copyJsonString(doc["staSsid"], next.staSsid, sizeof(next.staSsid));
        if (next.staSsid[0] == '\0') {
            next.staPass[0] = '\0';
        }
    }
    if (!doc["staPass"].isNull() && next.staSsid[0] != '\0') {
        copyJsonString(doc["staPass"], next.staPass, sizeof(next.staPass));
    }
    if (!doc["otaCheckUrl"].isNull()) {
        copyJsonString(doc["otaCheckUrl"], next.otaCheckUrl, sizeof(next.otaCheckUrl));
    }

    if (!doc["mode"].isNull()) {
        next.mode = static_cast<DisplayMode>(doc["mode"].as<uint8_t>());
    }
    if (!doc["dimMode"].isNull()) {
        next.dimMode = static_cast<DimMode>(doc["dimMode"].as<uint8_t>());
    }
    if (!doc["manualNight"].isNull()) {
        next.manualNight = doc["manualNight"].as<bool>();
    }
    if (!doc["dayBrightness"].isNull()) {
        next.dayBrightness = doc["dayBrightness"].as<uint8_t>();
    }
    if (!doc["nightBrightness"].isNull()) {
        next.nightBrightness = doc["nightBrightness"].as<uint8_t>();
    }
    if (!doc["theme"].isNull()) {
        next.theme = static_cast<ThemeId>(doc["theme"].as<uint8_t>());
    }
    if (!doc["customAccent"].isNull()) {
        uint32_t rgb = 0;
        if (parseHexRgb(doc["customAccent"].as<const char*>(), rgb)) {
            next.customAccentRgb = rgb;
        }
    }
    if (!doc["customEye"].isNull()) {
        uint32_t rgb = 0;
        if (parseHexRgb(doc["customEye"].as<const char*>(), rgb)) {
            next.customEyeRgb = rgb;
        }
    }
    if (!doc["faceStyle"].isNull()) {
        next.faceStyle = static_cast<FaceStyle>(doc["faceStyle"].as<uint8_t>());
    }
    if (!doc["rotation"].isNull()) {
        next.rotation = doc["rotation"].as<uint8_t>();
    }
    if (!doc["autoOffMinutes"].isNull()) {
        next.autoOffMinutes = doc["autoOffMinutes"].as<uint16_t>();
    }

    if (!doc["brakeThresholdG"].isNull()) {
        next.brakeThresholdG = doc["brakeThresholdG"].as<float>();
    }
    if (!doc["accelThresholdG"].isNull()) {
        next.accelThresholdG = doc["accelThresholdG"].as<float>();
    }
    if (!doc["cornerThresholdG"].isNull()) {
        next.cornerThresholdG = doc["cornerThresholdG"].as<float>();
    }
    if (!doc["flipLon"].isNull()) {
        next.flipLon = doc["flipLon"].as<bool>();
    }
    if (!doc["flipLat"].isNull()) {
        next.flipLat = doc["flipLat"].as<bool>();
    }

    if (!doc["danceEnabled"].isNull()) {
        next.danceEnabled = doc["danceEnabled"].as<bool>();
    }
    if (!doc["danceStyle"].isNull()) {
        next.danceStyle = static_cast<DanceStyle>(doc["danceStyle"].as<uint8_t>());
    }
    if (!doc["micSensitivity"].isNull()) {
        next.micSensitivity = doc["micSensitivity"].as<float>();
    }
    if (!doc["chimeEnabled"].isNull()) {
        next.chimeEnabled = doc["chimeEnabled"].as<bool>();
    }
    if (!doc["chimeFreqHz"].isNull()) {
        next.chimeFreqHz = doc["chimeFreqHz"].as<uint16_t>();
    }
    if (!doc["speedUnit"].isNull()) {
        next.speedUnit = static_cast<SpeedUnit>(doc["speedUnit"].as<uint8_t>());
    }
    if (!doc["speedoShowFace"].isNull()) {
        next.speedoShowFace = doc["speedoShowFace"].as<bool>();
    }
    if (!doc["highwayThresholdKmh"].isNull()) {
        next.highwayThresholdKmh = doc["highwayThresholdKmh"].as<float>();
    }
    if (!doc["buzzerEnabled"].isNull()) {
        next.buzzerEnabled = doc["buzzerEnabled"].as<bool>();
    }

    if (!doc["wantedPid"].isNull()) {
        next.wantedPid = doc["wantedPid"].as<uint8_t>();
    }
    if (!doc["tankCapacityL"].isNull()) {
        next.tankCapacityL = doc["tankCapacityL"].as<float>();
    }
    if (!doc["btName"].isNull()) {
        copyJsonString(doc["btName"], next.btName, sizeof(next.btName));
    }
    if (!doc["btMac"].isNull()) {
        copyJsonString(doc["btMac"], next.btMac, sizeof(next.btMac));
    }
    if (!doc["btPin"].isNull()) {
        copyJsonString(doc["btPin"], next.btPin, sizeof(next.btPin));
    }

    sanitizeConfig(next);
    if (!store_->save(next)) {
        sendJson(500, "{\"ok\":false,\"error\":\"Failed to persist configuration\"}");
        return;
    }

    const bool apChanged = (std::strcmp(cfg_->apSsid, next.apSsid) != 0) ||
                           (std::strcmp(cfg_->apPass, next.apPass) != 0);
    const bool staConfigSent = !doc["staSsid"].isNull() || !doc["staPass"].isNull();
    const bool staNeedsConnect = (next.staSsid[0] != '\0') && (WiFi.status() != WL_CONNECTED);
    const bool staChanged = (std::strcmp(cfg_->staSsid, next.staSsid) != 0) ||
                            (!doc["staPass"].isNull() && next.staSsid[0] != '\0') ||
                            (staConfigSent && staNeedsConnect);
    *cfg_ = next;
    if (obdLink_ != nullptr) {
        obdLink_->queueConfig(*cfg_);
    }

    if (apChanged) {
        staReconnectPending_ = false;
        sendJson(200, "{\"ok\":true,\"rebooting\":true}");
        pendingReboot_ = true;
        rebootAtMs_ = millis() + 800u;
    } else {
        if (staChanged) {
            staRetryCount_ = 0;
            staReconnectPending_ = true;
            staReconnectAtMs_ = millis() + 250u;
        }
        sendJson(200, "{\"ok\":true}");
    }
}

void WebPortal::applyStaConnection() {
    if (cfg_->staSsid[0] != '\0') {
        WiFi.mode(WIFI_AP_STA);
        WiFi.setSleep(false);
        WiFi.disconnect(false, false);
        const char* staPass = (cfg_->staPass[0] != '\0') ? cfg_->staPass : nullptr;
        WiFi.begin(cfg_->staSsid, staPass);
        lastStaAttemptMs_ = millis();
    } else {
        WiFi.disconnect(false);
        WiFi.mode(WIFI_AP);
        lastStaIpRaw_ = 0u;
        staRetryCount_ = 0;
        restartMdns();
    }
}

void WebPortal::handleWifiReconnect() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) {
        return;
    }
    if (cfg_->staSsid[0] == '\0') {
        sendJson(400, "{\"ok\":false,\"error\":\"No Internet Wi-Fi SSID saved\"}");
        return;
    }
    staRetryCount_ = 0;
    staReconnectPending_ = true;
    staReconnectAtMs_ = millis() + 150u;
    sendJson(200, "{\"ok\":true,\"message\":\"Reconnecting Internet Wi-Fi...\"}");
}

void WebPortal::handleCalibrate() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) {
        return;
    }
    if (sensors_->calibrateImuNow(*cfg_)) {
        store_->save(*cfg_);
        buzzer_->play(SoundEvent::CalibrateOk);
        sendJson(200, "{\"ok\":true}");
    } else {
        sendJson(400, "{\"ok\":false,\"error\":\"IMU not detected\"}");
    }
}

bool WebPortal::consumeSimReset() {
    const bool r = simResetFlag_;
    simResetFlag_ = false;
    return r;
}

void WebPortal::handleSimulate() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    if (!server_.hasArg("plain")) {
        sendJson(400, "{\"ok\":false,\"error\":\"Missing JSON body\"}");
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }

    const char* action = doc["action"] | "";
    const uint32_t nowMs = millis();
    SimulatorOverride& sim = sensors_->simulator();

    if (std::strcmp(action, "brake") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerBrake(nowMs, 2000u, -std::max(0.8f, cfg_->brakeThresholdG * 1.35f));
    } else if (std::strcmp(action, "scared") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerScared(nowMs, 2500u, -std::max(1.15f, cfg_->brakeThresholdG * 2.1f));
    } else if (std::strcmp(action, "surprised") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerSurprised(nowMs);
    } else if (std::strcmp(action, "chime") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerChime(nowMs);
    } else if (std::strcmp(action, "accel") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerAccel(nowMs, 2000u, std::max(0.7f, cfg_->accelThresholdG * 1.35f));
    } else if (std::strcmp(action, "left") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerCorner(-std::max(0.95f, cfg_->cornerThresholdG * 1.35f), nowMs);
    } else if (std::strcmp(action, "right") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerCorner(std::max(0.95f, cfg_->cornerThresholdG * 1.35f), nowMs);
    } else if (std::strcmp(action, "dance") == 0) {
        if (!doc["danceStyle"].isNull()) {
            cfg_->danceStyle = static_cast<DanceStyle>(doc["danceStyle"].as<uint8_t>());
            sanitizeConfig(*cfg_);
            store_->save(*cfg_);
        }
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerDance(nowMs);
    } else if (std::strcmp(action, "bored") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerBored(nowMs);
    } else if (std::strcmp(action, "tired") == 0) {
        sim.clearReactions();
        simResetFlag_ = true;
        sim.triggerTired(nowMs);
    } else if (std::strcmp(action, "speed") == 0) {
        float kmh = 0.0f;
        if (!doc["speedKmh"].isNull()) {
            kmh = doc["speedKmh"].as<float>();
        } else if (!doc["speedMph"].isNull()) {
            kmh = doc["speedMph"].as<float>() * 1.60934f;
        }
        sim.setSpeedKmh(kmh, nowMs);
    } else if (std::strcmp(action, "obdPid") == 0) {
        const uint8_t pid = doc["pid"] | cfg_->wantedPid;
        const float val = doc["val"] | 90.0f;
        cfg_->wantedPid = pid;
        sanitizeConfig(*cfg_);
        store_->save(*cfg_);
        sim.setObdPid(cfg_->wantedPid, val, nowMs);
    } else if (std::strcmp(action, "obdDtc") == 0) {
        const char* preset = doc["preset"] | "p0174";
        if (std::strcmp(preset, "clear") == 0) {
            sim.clearObdDtcs();
        } else if (std::strcmp(preset, "multi") == 0) {
            ObdDtcEntry list[2]{};
            std::strcpy(list[0].code, "P0174"); list[0].status = 'C';
            std::strcpy(list[0].desc, "System Too Lean (Bank 2)");
            std::strcpy(list[1].code, "P0300"); list[1].status = 'P';
            std::strcpy(list[1].desc, "Random/Multiple Cylinder Misfire Detected");
            sim.setObdDtcs(list, 2, true);
        } else {
            ObdDtcEntry e{};
            std::strcpy(e.code, "P0174"); e.status = 'C';
            std::strcpy(e.desc, "System Too Lean (Bank 2)");
            sim.setObdDtcs(&e, 1, true);
        }
    } else if (std::strcmp(action, "clear") == 0) {
        sim.clear();
        simResetFlag_ = true;
    } else {
        sendJson(400, "{\"ok\":false,\"error\":\"Unknown simulate action\"}");
        return;
    }

    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handleChimeLearn() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) {
        return;
    }
    sensors_->startChimeLearn(millis());
    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handleOtaUpload() {
    activityFlag_ = true;
    HTTPUpload& upload = server_.upload();

    if (upload.status == UPLOAD_FILE_START) {
        otaHeaderChecked_ = false;
        otaHeaderLen_ = 0;
        otaStarted_ = false;
        otaSuccess_ = false;
        otaError_.clear();
        otaWritten_ = 0;
        otaExpectedSize_ = 0;
        if (server_.hasArg("size")) {
            const long parsedSize = server_.arg("size").toInt();
            if (parsedSize > 0) {
                otaExpectedSize_ = static_cast<size_t>(parsedSize);
            }
        }
        if (!isAllowedMutationRequest(false)) {
            otaError_ = "Cross-origin request rejected";
            return;
        }
        if (gifPlayer_ != nullptr) {
            gifPlayer_->closeActive();
        }
        reportProgress("FLASHING", 0, "Starting...", true);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (!otaError_.empty() || upload.currentSize == 0) {
            return;
        }
        if (!otaHeaderChecked_) {
            const size_t need = std::min<size_t>(sizeof(otaHeader_) - otaHeaderLen_, upload.currentSize);
            std::memcpy(otaHeader_ + otaHeaderLen_, upload.buf, need);
            otaHeaderLen_ += need;
            if (otaHeaderLen_ < 14u) {
                return;
            }
            otaHeaderChecked_ = true;
            if (!OtaManifest::isValidEspImageHeader(otaHeader_, otaHeaderLen_, kExpectedChipId)) {
                otaError_ = "Invalid firmware image or wrong board target";
                return;
            }
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                otaError_ = Update.errorString();
                return;
            }
            otaStarted_ = true;
            if (Update.write(otaHeader_, otaHeaderLen_) != otaHeaderLen_) {
                otaError_ = Update.errorString();
                return;
            }
            const size_t rem = upload.currentSize - need;
            if (rem > 0 && Update.write(upload.buf + need, rem) != rem) {
                otaError_ = Update.errorString();
            }
            return;
        }
        if (otaStarted_) {
            if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
                otaError_ = Update.errorString();
            } else {
                otaWritten_ += upload.currentSize;
                char detail[32];
                int pct = -1;
                if (otaExpectedSize_ > 0u) {
                    pct = static_cast<int>(std::min<size_t>(99u, (otaWritten_ * 100u) / otaExpectedSize_));
                    std::snprintf(detail, sizeof(detail), "%d%% (%u KB)", pct,
                                  static_cast<unsigned>(otaWritten_ / 1024u));
                } else {
                    std::snprintf(detail, sizeof(detail), "%u KB", static_cast<unsigned>(otaWritten_ / 1024u));
                }
                reportProgress("FLASHING", pct, detail);
            }
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (otaStarted_ && otaError_.empty()) {
            if (Update.end(true)) {
                otaSuccess_ = true;
                reportProgress("FLASHING", 100, "Rebooting...", true);
            } else {
                otaError_ = Update.errorString();
            }
        } else if (otaStarted_) {
            Update.abort();
        } else if (otaError_.empty()) {
            otaError_ = "Incomplete firmware image";
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (otaStarted_) {
            Update.abort();
        }
        if (otaError_.empty()) {
            otaError_ = "Upload aborted";
        }
    }
}

void WebPortal::handleOtaFinish() {
    JsonDocument doc;
    const bool ok = otaSuccess_;
    const std::string errCopy = otaError_;
    otaHeaderChecked_ = false;
    otaHeaderLen_ = 0;
    otaStarted_ = false;
    otaSuccess_ = false;
    otaError_.clear();

    if (ok) {
        reportProgress("OTA COMPLETE", 100, "Rebooting...", true);
        doc["ok"] = true;
        doc["message"] = "Firmware uploaded. Rebooting...";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        pendingReboot_ = true;
        rebootAtMs_ = millis() + 600u;
    } else {
        doc["ok"] = false;
        doc["error"] = errCopy.empty() ? "Firmware update failed" : errCopy.c_str();
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
    }
}

void WebPortal::handleOtaCheck() {
    activityFlag_ = true;
    remoteOtaUrl_.clear();
    remoteOtaVersion_.clear();
    remoteOtaMd5_[0] = '\0';
    remoteOtaSize_ = 0;

    if (!isAllowedMutationRequest(false)) {
        return;
    }

    JsonDocument doc;
    doc["currentVersion"] = AppVersion::kFirmwareVersion;
    doc["board"] = AppVersion::kBoardTarget;
    doc["updateAvailable"] = false;

    if (WiFi.status() != WL_CONNECTED || static_cast<uint32_t>(WiFi.localIP()) == 0u) {
        doc["ok"] = false;
        doc["connected"] = false;
        doc["message"] = "STA Wi-Fi not connected. Configure a hotspot/router in Settings or upload a .bin file manually.";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }

    const char* checkUrl = (cfg_->otaCheckUrl[0] != '\0') ? cfg_->otaCheckUrl : AppVersion::kDefaultOtaManifestUrl;
    if (!OtaManifest::isSafeHttpsUrl(checkUrl)) {
        doc["ok"] = false;
        doc["connected"] = true;
        doc["message"] = "OTA Check URL must use HTTPS.";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }
    if (!hasTlsHeap()) {
        doc["ok"] = false;
        doc["connected"] = true;
        doc["message"] = "Low contiguous RAM for HTTPS. Reboot Dottie and retry.";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }

    String body;
    int code = 0;
    String fetchErr;
    if (fetchHttpsString(checkUrl, 10000u, kMaxJsonFetchBytes, body, code, fetchErr)) {
        JsonDocument manifest;
        if (!deserializeJson(manifest, body)) {
            const char* latestVer = manifest["version"] | "";
            const char* notes = manifest["notes"] | "";
            JsonObjectConst targetObj = manifest["targets"][AppVersion::kBoardTarget].as<JsonObjectConst>();
            const char* dlUrl = targetObj["url"] | "";
            const char* dlMd5 = targetObj["md5"] | "";
            const size_t dlSize = targetObj["size"] | 0u;

            doc["ok"] = true;
            doc["connected"] = true;
            doc["latestVersion"] = latestVer;
            doc["notes"] = notes;
            doc["downloadUrl"] = dlUrl;

            const bool hasTarget = !targetObj.isNull() && dlUrl[0] != '\0';
            const bool newer = (latestVer[0] != '\0') &&
                               (OtaManifest::compareSemver(latestVer, AppVersion::kFirmwareVersion) > 0);
            const bool validUrl = hasTarget && OtaManifest::isSafeHttpsUrl(dlUrl);
            doc["updateAvailable"] = (newer && validUrl);
            if (validUrl) {
                remoteOtaUrl_ = dlUrl;
                remoteOtaVersion_ = latestVer;
                remoteOtaSize_ = dlSize;
                if (OtaManifest::isValidMd5Hex(dlMd5)) {
                    std::strncpy(remoteOtaMd5_, dlMd5, sizeof(remoteOtaMd5_) - 1);
                    remoteOtaMd5_[sizeof(remoteOtaMd5_) - 1] = '\0';
                }
            }
            if (!hasTarget && latestVer[0] != '\0') {
                doc["message"] = String("Manifest missing target build for ") + AppVersion::kBoardTarget + ".";
            } else if (newer && validUrl) {
                doc["message"] = String("Update available: v") + latestVer +
                                 (notes[0] != '\0' ? (String(" — ") + notes) : String(""));
            } else if (latestVer[0] != '\0') {
                doc["message"] = String("Up to date (v") + AppVersion::kFirmwareVersion +
                                 ", latest v" + latestVer + ").";
            } else {
                doc["message"] = "Manifest missing version field.";
            }
        } else {
            doc["ok"] = false;
            doc["connected"] = true;
            doc["message"] = "Manifest response was not valid JSON.";
        }
    } else if (code > 0) {
        doc["ok"] = false;
        doc["connected"] = true;
        doc["httpCode"] = code;
        doc["message"] = String("HTTP ") + code + " from manifest URL.";
    } else {
        doc["ok"] = false;
        doc["connected"] = true;
        doc["message"] = String("Request failed: ") + fetchErr;
    }

    String out;
    serializeJson(doc, out);
    sendJson(200, out);
}

void WebPortal::handleOtaRemoteInstall() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    JsonDocument doc;
    if (WiFi.status() != WL_CONNECTED || static_cast<uint32_t>(WiFi.localIP()) == 0u) {
        doc["ok"] = false;
        doc["error"] = "STA Wi-Fi not connected";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }

    const std::string targetUrl = remoteOtaUrl_;
    if (!OtaManifest::isSafeHttpsUrl(targetUrl.c_str())) {
        doc["ok"] = false;
        doc["error"] = "No verified HTTPS firmware URL. Run Check GitHub Updates first.";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }

    if (gifPlayer_ != nullptr) {
        gifPlayer_->closeActive();
    }

    if (!hasTlsHeap()) {
        doc["ok"] = false;
        doc["error"] = "Low contiguous RAM for HTTPS. Reboot Dottie and retry.";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }

    WiFiClientSecure tlsClient;
    HTTPClient http;
    int code = 0;
    String connErr;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt > 0) {
            delay(250);
        }
        if (!openHttpsGet(tlsClient, http, targetUrl.c_str(), 15000u)) {
            doc["ok"] = false;
            doc["error"] = "Invalid OTA download URL";
            String out;
            serializeJson(doc, out);
            sendJson(400, out);
            return;
        }
        code = http.GET();
        if (code == HTTP_CODE_OK) {
            break;
        }
        char tlsBuf[8]{};
        const int tlsErr = (code < 0) ? tlsClient.lastError(tlsBuf, sizeof(tlsBuf)) : 0;
        connErr = formatHttpsError(code, tlsClient, targetUrl.c_str());
        http.end();
        tlsClient.stop();
        if (code > 0 || (tlsErr != 0 && tlsErr != -1)) {
            break;
        }
    }
    if (code != HTTP_CODE_OK) {
        doc["ok"] = false;
        doc["error"] = connErr.length() ? connErr : String("OTA download failed");
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }

    const int contentLen = http.getSize();
    WiFiClient* stream = http.getStreamPtr();
    if (stream == nullptr || !Update.begin(contentLen > 0 ? static_cast<size_t>(contentLen) : UPDATE_SIZE_UNKNOWN)) {
        const String err = Update.errorString();
        http.end();
        tlsClient.stop();
        doc["ok"] = false;
        doc["error"] = err.length() ? err : "Update.begin failed";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }
    if (OtaManifest::isValidMd5Hex(remoteOtaMd5_)) {
        Update.setMD5(remoteOtaMd5_);
    }
    reportProgress("OTA UPDATE", 0, "Connecting...", true);

    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[1024]);
    if (!buf) {
        Update.abort();
        http.end();
        tlsClient.stop();
        sendJson(500, "{\"ok\":false,\"error\":\"Out of memory\"}");
        return;
    }

    uint8_t hdrBuf[16]{};
    size_t hdrLen = 0;
    bool headerChecked = false;
    bool ok = true;
    String errMsg;
    uint32_t lastDataMs = millis();
    int remaining = contentLen;
    size_t totalWritten = 0;

    while ((http.connected() || stream->available() > 0) && (remaining > 0 || remaining == -1)) {
        const size_t avail = static_cast<size_t>(stream->available());
        if (avail > 0u) {
            const size_t toRead = std::min<size_t>(avail, 1024u);
            const int n = stream->readBytes(buf.get(), toRead);
            if (n > 0) {
                lastDataMs = millis();
                size_t offset = 0;
                if (!headerChecked) {
                    const size_t need = std::min<size_t>(sizeof(hdrBuf) - hdrLen, static_cast<size_t>(n));
                    std::memcpy(hdrBuf + hdrLen, buf.get(), need);
                    hdrLen += need;
                    offset = need;
                    if (hdrLen >= 14u) {
                        headerChecked = true;
                        if (!OtaManifest::isValidEspImageHeader(hdrBuf, hdrLen, kExpectedChipId)) {
                            ok = false;
                            errMsg = "Invalid firmware image or wrong board target";
                            break;
                        }
                        if (Update.write(hdrBuf, hdrLen) != hdrLen) {
                            ok = false;
                            errMsg = Update.errorString();
                            break;
                        }
                        totalWritten += hdrLen;
                    }
                }
                if (headerChecked && static_cast<size_t>(n) > offset) {
                    const size_t remBytes = static_cast<size_t>(n) - offset;
                    if (Update.write(buf.get() + offset, remBytes) != remBytes) {
                        ok = false;
                        errMsg = Update.errorString();
                        break;
                    }
                    totalWritten += remBytes;
                }
                if (remaining > 0) {
                    remaining -= n;
                }
                {
                    const size_t expected = (contentLen > 0) ? static_cast<size_t>(contentLen) : remoteOtaSize_;
                    char detail[32];
                    int pct = -1;
                    if (expected > 0u) {
                        pct = static_cast<int>(std::min<size_t>(99u, (totalWritten * 100u) / expected));
                        std::snprintf(detail, sizeof(detail), "%d%% (%u KB)", pct,
                                      static_cast<unsigned>(totalWritten / 1024u));
                    } else {
                        std::snprintf(detail, sizeof(detail), "%u KB", static_cast<unsigned>(totalWritten / 1024u));
                    }
                    reportProgress("FLASHING OTA", pct, detail);
                }
                yield();
            }
        } else {
            if (static_cast<uint32_t>(millis() - lastDataMs) > 12000u) {
                ok = false;
                errMsg = "Download timed out";
                break;
            }
            delay(2);
        }
    }

    if (ok && contentLen > 0 && remaining > 0) {
        ok = false;
        errMsg = "Incomplete firmware download";
    }
    if (ok && remoteOtaSize_ > 0u && totalWritten != remoteOtaSize_) {
        ok = false;
        errMsg = "Downloaded size mismatch";
    }
    if (ok && !headerChecked) {
        ok = false;
        errMsg = "Empty or truncated firmware response";
    }
    if (ok && !Update.end(true)) {
        ok = false;
        errMsg = Update.errorString();
    } else if (!ok) {
        Update.abort();
    }
    http.end();
    tlsClient.stop();

    if (ok) {
        reportProgress("OTA COMPLETE", 100, "Rebooting...", true);
        doc["ok"] = true;
        doc["message"] = "Firmware updated from GitHub! Rebooting...";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        pendingReboot_ = true;
        rebootAtMs_ = millis() + 600u;
    } else {
        doc["ok"] = false;
        doc["error"] = errMsg.length() ? errMsg : "Remote OTA failed";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
    }
}

void WebPortal::handleGetGifs() {
    JsonDocument doc;
    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
    doc["storage"] = (gifPlayer_ != nullptr) ? gifPlayer_->storageName() : "LittleFS";
    doc["sdPresent"] = (gifPlayer_ != nullptr) && gifPlayer_->isSdActive();
    doc["totalBytes"] = (gifPlayer_ != nullptr) ? gifPlayer_->totalBytes() : 0ull;
    doc["usedBytes"] = (gifPlayer_ != nullptr) ? gifPlayer_->usedBytes() : 0ull;
    doc["activePack"] = cfg_->gifPack;

    JsonArray packsArr = doc["installedPacks"].to<JsonArray>();
    if (fs != nullptr && fs->exists("/gifs")) {
        fs::File root = fs->open("/gifs");
        if (root && root.isDirectory()) {
            fs::File entry = root.openNextFile();
            while (entry) {
                if (entry.isDirectory()) {
                    const char* rawName = entry.name();
                    const char* base = std::strrchr(rawName, '/');
                    const char* packName = (base != nullptr) ? (base + 1) : rawName;
                    if (GifSlot::isValidPackId(packName)) {
                        packsArr.add(packName);
                    }
                }
                entry.close();
                entry = root.openNextFile();
            }
            root.close();
        }
    }

    JsonArray arr = doc["slots"].to<JsonArray>();
    char path[64];
    for (size_t i = 0; i < GifSlot::kSlotCount; ++i) {
        const char* name = GifSlot::slotName(i);
        GifSlot::formatPackGifPath(cfg_->gifPack, name, path, sizeof(path));
        JsonObject obj = arr.add<JsonObject>();
        obj["name"] = name;
        bool exists = (fs != nullptr) && (path[0] != '\0') && fs->exists(path);
        if (!exists && fs != nullptr && cfg_->gifPack[0] == '\0' && gifPlayer_ != nullptr && gifPlayer_->isSdActive()) {
            std::snprintf(path, sizeof(path), "/%s.gif", name);
            exists = fs->exists(path);
        }
        obj["exists"] = exists;
        if (exists) {
            fs::File f = fs->open(path, "r");
            obj["size"] = f ? static_cast<uint32_t>(f.size()) : 0u;
            if (f) {
                f.close();
            }
        } else {
            obj["size"] = 0u;
        }
    }

    String out;
    serializeJson(doc, out);
    sendJson(200, out);
}

void WebPortal::handleGifUpload() {
    activityFlag_ = true;
    HTTPUpload& upload = server_.upload();
    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;

    if (upload.status == UPLOAD_FILE_START) {
        gifUploadSlot_[0] = '\0';
        gifHeaderLen_ = 0;
        gifUploadSize_ = 0;
        gifUploadValid_ = false;
        gifUploadSuccess_ = false;
        gifUploadError_.clear();
        if (gifUploadFile_) {
            gifUploadFile_.close();
        }
        if (!isAllowedMutationRequest(false)) {
            gifUploadError_ = "Cross-origin request rejected";
            return;
        }

        if (fs == nullptr) {
            gifUploadError_ = "GIF storage not mounted";
            return;
        }

        const String slotArg = server_.arg("slot");
        if (!GifSlot::isValidSlotName(slotArg.c_str())) {
            gifUploadError_ = "Invalid GIF slot name";
            return;
        }
        std::strncpy(gifUploadSlot_, slotArg.c_str(), sizeof(gifUploadSlot_) - 1);
        gifUploadSlot_[sizeof(gifUploadSlot_) - 1] = '\0';

        if (!fs->exists("/gifs")) {
            fs->mkdir("/gifs");
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (!gifUploadError_.empty() || upload.currentSize == 0 || fs == nullptr) {
            return;
        }
        if (gifUploadSize_ + upload.currentSize > kMaxGifUploadBytes) {
            gifUploadError_ = "GIF exceeds 150 KB limit";
            if (gifUploadFile_) {
                gifUploadFile_.close();
                char tmpPath[40];
                std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s.tmp", gifUploadSlot_);
                fs->remove(tmpPath);
            }
            return;
        }

        size_t writeOffset = 0;
        if (!gifUploadValid_) {
            const size_t need = std::min<size_t>(sizeof(gifHeader_) - gifHeaderLen_, upload.currentSize);
            std::memcpy(gifHeader_ + gifHeaderLen_, upload.buf, need);
            gifHeaderLen_ += need;
            writeOffset = need;
            if (gifHeaderLen_ < sizeof(gifHeader_)) {
                return;
            }
            if (!GifSlot::isValidGifHeader(gifHeader_, gifHeaderLen_)) {
                gifUploadError_ = "Invalid GIF file (expected GIF87a/GIF89a header)";
                return;
            }
            const uint64_t tot = gifPlayer_->totalBytes();
            const uint64_t used = gifPlayer_->usedBytes();
            const uint64_t freeBytes = (tot > used) ? (tot - used) : 0ull;
            if (freeBytes < 16384ull) {
                gifUploadError_ = "Storage full";
                return;
            }
            char tmpPath[40];
            std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s.tmp", gifUploadSlot_);
            gifUploadFile_ = fs->open(tmpPath, "w");
            if (!gifUploadFile_) {
                gifUploadError_ = "Failed to open destination file";
                return;
            }
            if (gifUploadFile_.write(gifHeader_, gifHeaderLen_) != gifHeaderLen_) {
                gifUploadError_ = "Write failed (storage full?)";
                gifUploadFile_.close();
                fs->remove(tmpPath);
                return;
            }
            gifUploadSize_ += gifHeaderLen_;
            gifUploadValid_ = true;
        }

        if (gifUploadFile_ && upload.currentSize > writeOffset) {
            const size_t rem = upload.currentSize - writeOffset;
            const size_t written = gifUploadFile_.write(upload.buf + writeOffset, rem);
            if (written != rem) {
                gifUploadError_ = "Write failed (storage full?)";
                gifUploadFile_.close();
                char tmpPath[40];
                std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s.tmp", gifUploadSlot_);
                fs->remove(tmpPath);
            } else {
                gifUploadSize_ += rem;
            }
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (gifUploadFile_) {
            gifUploadFile_.close();
        }
        if (fs != nullptr && gifUploadError_.empty() && gifUploadValid_) {
            if (gifPlayer_ != nullptr) {
                gifPlayer_->closeActive();
            }
            char tmpPath[40];
            char dstPath[32];
            std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s.tmp", gifUploadSlot_);
            GifSlot::formatGifPath(gifUploadSlot_, dstPath, sizeof(dstPath));
            if (fs->exists(dstPath)) {
                fs->remove(dstPath);
            }
            if (fs->rename(tmpPath, dstPath)) {
                gifUploadSuccess_ = true;
                if (cfg_->gifPack[0] != '\0') {
                    cfg_->gifPack[0] = '\0';
                    store_->save(*cfg_);
                }
            } else {
                fs->remove(tmpPath);
                gifUploadError_ = "Failed to finalize GIF file";
            }
        } else if (fs != nullptr && gifUploadSlot_[0] != '\0') {
            char tmpPath[40];
            std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s.tmp", gifUploadSlot_);
            if (fs->exists(tmpPath)) {
                fs->remove(tmpPath);
            }
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (gifUploadFile_) {
            gifUploadFile_.close();
        }
        if (fs != nullptr && gifUploadSlot_[0] != '\0') {
            char tmpPath[40];
            std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s.tmp", gifUploadSlot_);
            if (fs->exists(tmpPath)) {
                fs->remove(tmpPath);
            }
        }
        if (gifUploadError_.empty()) {
            gifUploadError_ = "GIF upload aborted";
        }
    }
}

void WebPortal::handleGifUploadFinish() {
    JsonDocument doc;
    const bool ok = gifUploadSuccess_;
    char slotCopy[16];
    std::strncpy(slotCopy, gifUploadSlot_, sizeof(slotCopy) - 1);
    slotCopy[sizeof(slotCopy) - 1] = '\0';
    const std::string errCopy = gifUploadError_;

    gifUploadSlot_[0] = '\0';
    gifHeaderLen_ = 0;
    gifUploadSize_ = 0;
    gifUploadValid_ = false;
    gifUploadSuccess_ = false;
    gifUploadError_.clear();

    if (ok) {
        doc["ok"] = true;
        doc["slot"] = slotCopy;
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
    } else {
        doc["ok"] = false;
        doc["error"] = errCopy.empty() ? "GIF upload failed" : errCopy.c_str();
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
    }
}

void WebPortal::handleGifDelete() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    if (!server_.hasArg("plain")) {
        sendJson(400, "{\"ok\":false,\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }
    const char* slot = doc["slot"] | "";
    if (!GifSlot::isValidSlotName(slot)) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid slot\"}");
        return;
    }
    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
    if (gifPlayer_ != nullptr) {
        gifPlayer_->closeActive();
    }
    char path[32];
    GifSlot::formatGifPath(slot, path, sizeof(path));
    if (fs != nullptr && fs->exists(path)) {
        fs->remove(path);
    } else if (fs != nullptr && cfg_->gifPack[0] == '\0' && gifPlayer_ != nullptr && gifPlayer_->isSdActive()) {
        std::snprintf(path, sizeof(path), "/%s.gif", slot);
        if (fs->exists(path)) {
            fs->remove(path);
        }
    }
    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handlePacksList() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) {
        return;
    }
    if (WiFi.status() != WL_CONNECTED || static_cast<uint32_t>(WiFi.localIP()) == 0u) {
        JsonDocument doc;
        doc["ok"] = false;
        doc["connected"] = false;
        doc["error"] = "STA Wi-Fi not connected. Set your hotspot/router in Settings first.";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }

    if (!hasTlsHeap()) {
        JsonDocument doc;
        doc["ok"] = false;
        doc["connected"] = true;
        doc["error"] = "Low contiguous RAM for HTTPS. Reboot Dottie and retry.";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }

    String body;
    int code = 0;
    String fetchErr;
    if (!fetchHttpsString(AppVersion::kDefaultPacksIndexUrl, 10000u, kMaxJsonFetchBytes, body, code, fetchErr)) {
        JsonDocument doc;
        doc["ok"] = false;
        doc["connected"] = true;
        doc["error"] = fetchErr.length() ? fetchErr : String("Failed to fetch packs index.");
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }

    JsonDocument indexDoc;
    if (deserializeJson(indexDoc, body)) {
        JsonDocument doc;
        doc["ok"] = false;
        doc["error"] = "Invalid packs index JSON.";
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
        return;
    }

    JsonDocument doc;
    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
    doc["ok"] = true;
    doc["connected"] = true;
    doc["baseUrl"] = AppVersion::kDefaultPacksBaseUrl;
    JsonArray outPacks = doc["packs"].to<JsonArray>();
    JsonArrayConst inPacks = indexDoc["packs"].as<JsonArrayConst>();
    for (JsonObjectConst p : inPacks) {
        const char* id = p["id"] | "";
        if (!GifSlot::isValidPackId(id)) {
            continue;
        }
        const char* remoteRev = p["rev"] | "";
        const bool installed = isPackInstalled(fs, id);
        bool allSlotsPresent = installed && (fs != nullptr);
        JsonObject dst = outPacks.add<JsonObject>();
        dst["id"] = id;
        dst["name"] = p["name"] | id;
        dst["desc"] = p["desc"] | "";
        dst["rev"] = remoteRev;
        dst["installed"] = installed;
        JsonArray dstSlots = dst["slots"].to<JsonArray>();
        JsonArrayConst inSlots = p["slots"].as<JsonArrayConst>();
        for (JsonVariantConst s : inSlots) {
            const char* sName = s.as<const char*>();
            if (GifSlot::isValidSlotName(sName)) {
                dstSlots.add(sName);
                if (allSlotsPresent) {
                    char slotPath[64];
                    GifSlot::formatPackGifPath(id, sName, slotPath, sizeof(slotPath));
                    if (slotPath[0] == '\0' || !fs->exists(slotPath)) {
                        allSlotsPresent = false;
                    }
                }
            }
        }
        bool updateAvailable = false;
        if (installed) {
            char localRev[20]{};
            readPackRev(fs, id, localRev, sizeof(localRev));
            updateAvailable = !allSlotsPresent ||
                              (GifSlot::isValidPackRev(remoteRev) && std::strcmp(localRev, remoteRev) != 0);
        }
        dst["updateAvailable"] = updateAvailable;
    }

    String out;
    serializeJson(doc, out);
    sendJson(200, out);
}

void WebPortal::handlePacksPreview() {
    activityFlag_ = true;
    String idStr = server_.arg("id");
    String slotStr = server_.hasArg("slot") ? server_.arg("slot") : String("idle");
    if (!GifSlot::isValidPackId(idStr.c_str()) || !GifSlot::isValidSlotName(slotStr.c_str())) {
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(400, "text/plain", "Invalid pack/slot");
        return;
    }

    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
    if (fs != nullptr) {
        char localPath[64];
        GifSlot::formatPackGifPath(idStr.c_str(), slotStr.c_str(), localPath, sizeof(localPath));
        if (fs->exists(localPath)) {
            fs::File f = fs->open(localPath, "r");
            if (f) {
                server_.sendHeader("Cache-Control", "public, max-age=3600");
                server_.streamFile(f, "image/gif");
                f.close();
                return;
            }
        }
    }

    if (WiFi.status() != WL_CONNECTED || static_cast<uint32_t>(WiFi.localIP()) == 0u || !hasTlsHeap()) {
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(503, "text/plain", "Preview unavailable");
        return;
    }

    char url[220];
    std::snprintf(url, sizeof(url), "%s%s/%s.gif", AppVersion::kDefaultPacksBaseUrl, idStr.c_str(), slotStr.c_str());

    WiFiClientSecure tlsClient;
    HTTPClient http;
    if (!openHttpsGet(tlsClient, http, url, 10000u)) {
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(502, "text/plain", "Preview connect failed");
        return;
    }

    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        tlsClient.stop();
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(404, "text/plain", "Preview not found");
        return;
    }

    const int contentLen = http.getSize();
    WiFiClient* stream = http.getStreamPtr();
    WiFiClient client = server_.client();
    if (stream == nullptr || !client.connected()) {
        http.end();
        tlsClient.stop();
        return;
    }

    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[1024]);
    if (!buf) {
        http.end();
        tlsClient.stop();
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(500, "text/plain", "Out of memory");
        return;
    }

    server_.sendHeader("Cache-Control", "public, max-age=3600");
    server_.setContentLength(contentLen > 0 ? static_cast<size_t>(contentLen) : CONTENT_LENGTH_UNKNOWN);
    server_.send(200, "image/gif", "");

    int remaining = contentLen;
    uint32_t lastDataMs = millis();
    while (client.connected() && (http.connected() || stream->available() > 0) &&
           (remaining > 0 || remaining == -1)) {
        const size_t avail = static_cast<size_t>(stream->available());
        if (avail > 0u) {
            const size_t toRead = std::min<size_t>(avail, 1024u);
            const int n = stream->readBytes(buf.get(), toRead);
            if (n > 0) {
                lastDataMs = millis();
                size_t sent = 0;
                while (sent < static_cast<size_t>(n) && client.connected()) {
                    const size_t w = client.write(buf.get() + sent, static_cast<size_t>(n) - sent);
                    if (w == 0u) {
                        delay(2);
                        break;
                    }
                    sent += w;
                }
                if (remaining > 0) {
                    remaining -= n;
                }
                yield();
            }
        } else {
            if (static_cast<uint32_t>(millis() - lastDataMs) > 6000u) {
                break;
            }
            delay(2);
        }
    }
    http.end();
    tlsClient.stop();
}

void WebPortal::handlePacksInstall() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    JsonDocument doc;
    if (WiFi.status() != WL_CONNECTED || static_cast<uint32_t>(WiFi.localIP()) == 0u) {
        doc["ok"] = false;
        doc["error"] = "STA Wi-Fi not connected.";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }

    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
    if (fs == nullptr) {
        doc["ok"] = false;
        doc["error"] = "GIF storage not mounted.";
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
        return;
    }

    if (!server_.hasArg("plain")) {
        sendJson(400, "{\"ok\":false,\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument req;
    if (deserializeJson(req, server_.arg("plain"))) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }

    const char* packId = req["id"] | "";
    if (!GifSlot::isValidPackId(packId)) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid pack id\"}");
        return;
    }
    const char* packRev = req["rev"] | "";

    if (gifPlayer_ != nullptr) {
        gifPlayer_->closeActive();
    }
    if (!hasTlsHeap()) {
        sendJson(400, "{\"ok\":false,\"error\":\"Low contiguous RAM for HTTPS. Reboot Dottie and retry.\"}");
        return;
    }
    const uint64_t tot = gifPlayer_->totalBytes();
    const uint64_t used = gifPlayer_->usedBytes();
    const uint64_t freeBytes = (tot > used) ? (tot - used) : 0ull;
    if (freeBytes < 32768ull) {
        sendJson(400, "{\"ok\":false,\"error\":\"Not enough free storage for GIF pack\"}");
        return;
    }
    if (!fs->exists("/gifs")) {
        fs->mkdir("/gifs");
    }
    char dirPath[40];
    std::snprintf(dirPath, sizeof(dirPath), "/gifs/%s", packId);
    const bool dirExisted = fs->exists(dirPath);
    if (!dirExisted) {
        fs->mkdir(dirPath);
    }

    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[1024]);
    if (!buf) {
        sendJson(500, "{\"ok\":false,\"error\":\"Out of memory\"}");
        return;
    }

    uint32_t downloaded = 0;
    uint32_t failed = 0;
    String lastErr;
    WiFiClientSecure tlsClient;

    const char* slotList[GifSlot::kSlotCount]{};
    size_t slotCount = 0;
    JsonArrayConst reqSlots = req["slots"].as<JsonArrayConst>();
    if (reqSlots.isNull()) {
        for (size_t i = 0; i < GifSlot::kSlotCount; ++i) {
            slotList[slotCount++] = GifSlot::slotName(i);
        }
    } else {
        for (JsonVariantConst s : reqSlots) {
            const char* slot = s | "";
            if (!GifSlot::isValidSlotName(slot)) {
                continue;
            }
            bool dup = false;
            for (size_t j = 0; j < slotCount; ++j) {
                if (std::strcmp(slotList[j], slot) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup && slotCount < GifSlot::kSlotCount) {
                slotList[slotCount++] = slot;
            }
        }
    }

    for (size_t i = 0; i < slotCount; ++i) {
        const char* slot = slotList[i];
        {
            const int pct = (slotCount > 0u) ? static_cast<int>((i * 100u) / slotCount) : 0;
            char detail[32];
            std::snprintf(detail, sizeof(detail), "%u / %u GIFs",
                          static_cast<unsigned>(i + 1u), static_cast<unsigned>(slotCount));
            reportProgress("FACE PACK", pct, detail, true);
        }

        const uint64_t curTot = gifPlayer_->totalBytes();
        const uint64_t curUsed = gifPlayer_->usedBytes();
        if (((curTot > curUsed) ? (curTot - curUsed) : 0ull) < 16384ull) {
            ++failed;
            break;
        }

        char url[220];
        std::snprintf(url, sizeof(url), "%s%s/%s.gif", AppVersion::kDefaultPacksBaseUrl, packId, slot);

        HTTPClient http;
        if (!openHttpsGet(tlsClient, http, url, 10000u)) {
            ++failed;
            continue;
        }
        const int code = http.GET();
        if (code != HTTP_CODE_OK) {
            if (lastErr.isEmpty()) {
                lastErr = formatHttpsError(code, tlsClient, url);
            }
            http.end();
            tlsClient.stop();
            ++failed;
            continue;
        }

        char tmpPath[64];
        char dstPath[64];
        std::snprintf(tmpPath, sizeof(tmpPath), "/gifs/%s/%s.tmp", packId, slot);
        GifSlot::formatPackGifPath(packId, slot, dstPath, sizeof(dstPath));

        fs::File f = fs->open(tmpPath, "w");
        if (!f) {
            http.end();
            tlsClient.stop();
            ++failed;
            continue;
        }

        WiFiClient* stream = http.getStreamPtr();
        const int contentLen = http.getSize();
        int remaining = contentLen;
        uint8_t hdr[6]{};
        size_t hdrLen = 0;
        size_t slotWritten = 0;
        bool headerChecked = false;
        bool slotOk = (stream != nullptr) && (contentLen <= static_cast<int>(kMaxGifUploadBytes));
        uint32_t lastDataMs = millis();

        while (slotOk && (http.connected() || stream->available() > 0) && (remaining > 0 || remaining == -1)) {
            const size_t avail = static_cast<size_t>(stream->available());
            if (avail > 0u) {
                const size_t toRead = std::min<size_t>(avail, 1024u);
                const int n = stream->readBytes(buf.get(), toRead);
                if (n > 0) {
                    lastDataMs = millis();
                    if (slotWritten + static_cast<size_t>(n) > kMaxGifUploadBytes) {
                        slotOk = false;
                        break;
                    }
                    size_t offset = 0;
                    if (!headerChecked) {
                        const size_t need = std::min<size_t>(sizeof(hdr) - hdrLen, static_cast<size_t>(n));
                        std::memcpy(hdr + hdrLen, buf.get(), need);
                        hdrLen += need;
                        offset = need;
                        if (hdrLen >= sizeof(hdr)) {
                            headerChecked = true;
                            if (!GifSlot::isValidGifHeader(hdr, hdrLen)) {
                                slotOk = false;
                                break;
                            }
                            if (f.write(hdr, hdrLen) != hdrLen) {
                                slotOk = false;
                                break;
                            }
                            slotWritten += hdrLen;
                        }
                    }
                    if (headerChecked && static_cast<size_t>(n) > offset) {
                        const size_t rem = static_cast<size_t>(n) - offset;
                        if (f.write(buf.get() + offset, rem) != rem) {
                            slotOk = false;
                            break;
                        }
                        slotWritten += rem;
                    }
                    if (remaining > 0) {
                        remaining -= n;
                    }
                    yield();
                }
            } else {
                if (static_cast<uint32_t>(millis() - lastDataMs) > 8000u) {
                    slotOk = false;
                    break;
                }
                delay(2);
            }
        }
        if (contentLen > 0 && remaining > 0) {
            slotOk = false;
        }
        f.close();
        http.end();
        tlsClient.stop();

        if (slotOk && headerChecked) {
            if (fs->exists(dstPath)) {
                fs->remove(dstPath);
            }
            if (fs->rename(tmpPath, dstPath)) {
                ++downloaded;
            } else {
                fs->remove(tmpPath);
                ++failed;
            }
        } else {
            fs->remove(tmpPath);
            ++failed;
        }
    }

    if (downloaded > 0u) {
        char revPath[48];
        std::snprintf(revPath, sizeof(revPath), "/gifs/%s/.rev", packId);
        if (failed == 0u && GifSlot::isValidPackRev(packRev)) {
            writePackRev(fs, packId, packRev);
        } else if (failed > 0u && fs->exists(revPath)) {
            fs->remove(revPath);
        }
        reportProgress("FACE PACK", 100, "Done!", true);
        std::strncpy(cfg_->gifPack, packId, sizeof(cfg_->gifPack) - 1);
        cfg_->gifPack[sizeof(cfg_->gifPack) - 1] = '\0';
        cfg_->faceStyle = FaceStyle::CustomGif;
        sanitizeConfig(*cfg_);
        store_->save(*cfg_);
        doc["ok"] = true;
        doc["id"] = packId;
        doc["downloaded"] = downloaded;
        doc["failed"] = failed;
        String out;
        serializeJson(doc, out);
        sendJson(200, out);
    } else {
        if (!dirExisted && fs->exists(dirPath)) {
            fs->rmdir(dirPath);
        }
        doc["ok"] = false;
        doc["error"] = lastErr.length() ? lastErr : String("Failed to download pack GIFs.");
        String out;
        serializeJson(doc, out);
        sendJson(400, out);
    }
}

void WebPortal::handlePacksSelect() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    if (!server_.hasArg("plain")) {
        sendJson(400, "{\"ok\":false,\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument req;
    if (deserializeJson(req, server_.arg("plain"))) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }
    const char* packId = req["id"] | "";
    if (packId[0] != '\0') {
        if (!GifSlot::isValidPackId(packId)) {
            sendJson(400, "{\"ok\":false,\"error\":\"Invalid pack id\"}");
            return;
        }
        fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
        if (!isPackInstalled(fs, packId)) {
            sendJson(404, "{\"ok\":false,\"error\":\"Pack not installed\"}");
            return;
        }
    }
    if (gifPlayer_ != nullptr) {
        gifPlayer_->closeActive();
    }
    std::strncpy(cfg_->gifPack, packId, sizeof(cfg_->gifPack) - 1);
    cfg_->gifPack[sizeof(cfg_->gifPack) - 1] = '\0';
    sanitizeConfig(*cfg_);
    store_->save(*cfg_);
    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handlePacksDelete() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(true)) {
        return;
    }
    if (!server_.hasArg("plain")) {
        sendJson(400, "{\"ok\":false,\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument req;
    if (deserializeJson(req, server_.arg("plain"))) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }
    const char* packId = req["id"] | "";
    if (!GifSlot::isValidPackId(packId)) {
        sendJson(400, "{\"ok\":false,\"error\":\"Invalid pack id\"}");
        return;
    }
    const char* packRev = req["rev"] | "";

    if (gifPlayer_ != nullptr) {
        gifPlayer_->closeActive();
    }
    fs::FS* fs = (gifPlayer_ != nullptr) ? gifPlayer_->storageFs() : nullptr;
    if (fs != nullptr) {
        char dirPath[40];
        std::snprintf(dirPath, sizeof(dirPath), "/gifs/%s", packId);
        if (fs->exists(dirPath)) {
            fs::File dir = fs->open(dirPath);
            if (dir && dir.isDirectory()) {
                fs::File entry = dir.openNextFile();
                while (entry) {
                    const char* rawName = entry.name();
                    const char* base = std::strrchr(rawName, '/');
                    const char* fname = (base != nullptr) ? (base + 1) : rawName;
                    char fullPath[96];
                    std::snprintf(fullPath, sizeof(fullPath), "%s/%s", dirPath, fname);
                    entry.close();
                    fs->remove(fullPath);
                    entry = dir.openNextFile();
                }
                dir.close();
            }
            fs->rmdir(dirPath);
        }
    }

    if (std::strcmp(cfg_->gifPack, packId) == 0) {
        cfg_->gifPack[0] = '\0';
        store_->save(*cfg_);
    }
    sendJson(200, "{\"ok\":true}");
}

const char* WebPortal::moodName(IdleMood mood) {
    switch (mood) {
        case IdleMood::Happy:       return "Happy";
        case IdleMood::Chill:       return "Chill";
        case IdleMood::Curious:     return "Curious";
        case IdleMood::Mischievous: return "Mischievous";
        case IdleMood::Sleepy:      return "Sleepy";
        default:                    return "Happy";
    }
}

const char* WebPortal::stateName(ReactionState state) {
    switch (state) {
        case ReactionState::Idle:            return "Idle";
        case ReactionState::Sleepy:          return "Sleepy";
        case ReactionState::HighSpeed:       return "High Speed";
        case ReactionState::Dancing:         return "Dancing";
        case ReactionState::HardCornerLeft:  return "Hard Left";
        case ReactionState::HardCornerRight: return "Hard Right";
        case ReactionState::HardAccel:       return "Hard Accel";
        case ReactionState::HardBrake:       return "Hard Brake";
        case ReactionState::Surprised:       return "Surprised";
        case ReactionState::Scared:          return "Scared";
        case ReactionState::ChimeParked:     return "Chime (Parked)";
        case ReactionState::ChimeDriving:    return "Chime (Alert)";
        case ReactionState::ObdAlert:        return "OBD Alert";
        default:                             return "Idle";
    }
}

void WebPortal::setObdRuntimeState(const ObdSnapshot& obd) {
    runtimeObd_ = obd;
}

void WebPortal::handleGetObd() {
    JsonDocument doc;
    doc["linkAlive"] = runtimeObd_.linkAlive;
    doc["bt"] = runtimeObd_.btState;
    doc["elm"] = runtimeObd_.elmState;
    doc["proto"] = runtimeObd_.proto;
    doc["mac"] = runtimeObd_.mac;
    doc["err"] = runtimeObd_.lastError;
    doc["wantedPid"] = cfg_->wantedPid;

    const bool imperial = (cfg_->speedUnit == SpeedUnit::Mph);
    const PidMeta* meta = PidCatalog::findById(cfg_->wantedPid);
    const bool pidMatch = runtimeObd_.wantedValid && (runtimeObd_.wantedPid == cfg_->wantedPid);
    doc["wantedName"] = meta ? meta->shortName : "PID";
    doc["wantedVal"] = (meta && pidMatch) ? PidCatalog::toDisplayValue(meta->id, runtimeObd_.wantedValSi, imperial) : 0.0f;
    doc["wantedUnit"] = PidCatalog::unitLabel(cfg_->wantedPid, imperial);
    doc["wantedValid"] = pidMatch;
    doc["sup"] = runtimeObd_.supportedMask;
    doc["mil"] = runtimeObd_.milOn;
    doc["dtcTotal"] = runtimeObd_.dtcTotal;
    doc["simActive"] = runtimeObd_.simActive;

    JsonArray arr = doc["dtcs"].to<JsonArray>();
    for (uint8_t i = 0; i < runtimeObd_.dtcCount && i < ObdDtcMsg::kMaxDtcs; ++i) {
        JsonObject o = arr.add<JsonObject>();
        o["code"] = runtimeObd_.dtcs[i].code;
        char st[2] = {runtimeObd_.dtcs[i].status, '\0'};
        o["status"] = st;
        o["desc"] = runtimeObd_.dtcs[i].desc;
    }

    String out;
    out.reserve(1024);
    serializeJson(doc, out);
    sendJson(200, out);
}

void WebPortal::handlePostObdClear() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) return;
    if (runtimeObd_.simActive) {
        sensors_->simulator().clearObdDtcs();
        sendJson(200, "{\"ok\":true,\"sim\":true}");
        return;
    }
    if (obdLink_ == nullptr || !runtimeObd_.linkAlive) {
        sendJson(409, "{\"ok\":false,\"error\":\"OBD bridge not connected\"}");
        return;
    }
    obdLink_->queueCommand("clear_dtc");
    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handlePostObdScan() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) return;
    if (obdLink_ == nullptr || !runtimeObd_.linkAlive) {
        sendJson(409, "{\"ok\":false,\"error\":\"OBD bridge not connected\"}");
        return;
    }
    obdLink_->queueCommand("scan_dtc");
    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handlePostObdReconnect() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) return;
    if (obdLink_ == nullptr || !runtimeObd_.linkAlive) {
        sendJson(409, "{\"ok\":false,\"error\":\"OBD bridge not connected\"}");
        return;
    }
    obdLink_->queueCommand("reconnect_bt");
    sendJson(200, "{\"ok\":true}");
}

void WebPortal::handlePostObdResetTrip() {
    activityFlag_ = true;
    if (!isAllowedMutationRequest(false)) return;
    if (obdLink_ == nullptr || !runtimeObd_.linkAlive) {
        sendJson(409, "{\"ok\":false,\"error\":\"OBD bridge not connected\"}");
        return;
    }
    obdLink_->queueCommand("reset_trip");
    sendJson(200, "{\"ok\":true}");
}
