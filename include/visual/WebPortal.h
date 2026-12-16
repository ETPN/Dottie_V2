#pragma once

#include <FS.h>
#include <WebServer.h>
#include <atomic>
#include <cstdint>
#include <string>

#include "BuzzerAudio.h"
#include "ConfigModel.h"
#include "ConfigStore.h"
#include "GifPlayer.h"
#include "ObdLink.h"
#include "PersonalityEngine.h"
#include "SensorHub.h"

class WebPortal {
public:
    using ProgressCallback = void (*)(const char* title, int progressPct, const char* subtitle);

    void begin(DottieConfig& cfg, ConfigStore& store, SensorHub& sensors, BuzzerAudio& buzzer,
               GifPlayer& gifPlayer, ObdLink* obdLink = nullptr);
    void setProgressCallback(ProgressCallback cb);
    void handleClient();
    void setRuntimeState(const PersonalityOutput& p, bool isNight, uint32_t fps, bool screenOff = false);
    void setObdRuntimeState(const ObdSnapshot& obd);
    bool consumeActivity();
    bool consumeSimReset();

private:
    void handleRoot();
    void handleGetStatus();
    void handleGetObd();
    void handlePostObdClear();
    void handlePostObdScan();
    void handlePostObdReconnect();
    void handlePostObdResetTrip();
    void handleGetConfig();
    void handlePostConfig();
    void handleCalibrate();
    void handleSimulate();
    void handleChimeLearn();
    void handleOtaFinish();
    void handleOtaUpload();
    void handleOtaCheck();
    void handleOtaRemoteInstall();
    void handleGetGifs();
    void handleGifUploadFinish();
    void handleGifUpload();
    void handleGifDelete();
    void handlePacksList();
    void handlePacksPreview();
    void handlePacksInstall();
    void handlePacksSelect();
    void handlePacksDelete();
    void handleWifiReconnect();
    void applyStaConnection();
    void restartMdns();
    void reportProgress(const char* title, int pct, const char* detail, bool force = false);
    bool isAllowedMutationRequest(bool requireJson);
    void sendJson(int code, const String& body);
    void sendJson(int code, const char* body);

    static const char* moodName(IdleMood mood);
    static const char* stateName(ReactionState state);

    WebServer server_{80};
    DottieConfig* cfg_ = nullptr;
    ConfigStore* store_ = nullptr;
    SensorHub* sensors_ = nullptr;
    BuzzerAudio* buzzer_ = nullptr;
    GifPlayer* gifPlayer_ = nullptr;
    ObdLink* obdLink_ = nullptr;

    PersonalityOutput runtimePersonality_{};
    ObdSnapshot runtimeObd_{};
    bool runtimeIsNight_ = false;
    uint32_t runtimeFps_ = 0;
    bool runtimeScreenOff_ = false;
    bool activityFlag_ = false;
    bool simResetFlag_ = false;
    std::atomic<bool> mdnsReinitPending_{false};
    std::atomic<bool> staDisconnectedEvent_{false};
    uint32_t lastStaIpRaw_ = 0u;
    bool staReconnectPending_ = false;
    uint32_t staReconnectAtMs_ = 0;
    uint32_t lastStaAttemptMs_ = 0;
    uint8_t staRetryCount_ = 0;

    bool otaHeaderChecked_ = false;
    uint8_t otaHeader_[16]{};
    size_t otaHeaderLen_ = 0;
    bool otaStarted_ = false;
    bool otaSuccess_ = false;
    std::string otaError_;
    size_t otaExpectedSize_ = 0;
    size_t otaWritten_ = 0;
    ProgressCallback progressCb_ = nullptr;
    uint32_t lastProgressDrawMs_ = 0;
    std::string remoteOtaUrl_;
    std::string remoteOtaVersion_;
    char remoteOtaMd5_[33]{};
    size_t remoteOtaSize_ = 0;

    bool pendingReboot_ = false;
    uint32_t rebootAtMs_ = 0;

    fs::File gifUploadFile_;
    char gifUploadSlot_[16]{};
    uint8_t gifHeader_[6]{};
    size_t gifHeaderLen_ = 0;
    size_t gifUploadSize_ = 0;
    bool gifUploadValid_ = false;
    bool gifUploadSuccess_ = false;
    std::string gifUploadError_;
};
