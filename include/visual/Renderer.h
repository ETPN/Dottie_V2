#pragma once

#include <cstdint>

#include "ConfigModel.h"
#include "DisplayGeometry.h"
#include "DottieCanvas.h"
#include "ObdTypes.h"
#include "PersonalityEngine.h"
#include "SensorSnapshot.h"

struct VisualOverlayState {
    bool dtcPopupActive = false;
    uint8_t dtcPageIndex = 0;
    const char* toastTitle = nullptr;
    const char* toastDetail = nullptr;
    bool toastError = false;
};

class GifPlayer;

struct DirtyRect {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
    bool fullScreen;
    bool skipPush;
    bool pushRing;
    int16_t ringInnerR;
    int16_t ringOuterR;
};

class Renderer {
public:
    void drawBootSplash(DottieCanvas& spr, float progress, const DottieConfig& cfg);
    void drawTransferOverlay(DottieCanvas& spr, const char* title, int progressPct,
                             const char* subtitle, const DottieConfig& cfg);
    void invalidateCache();
    DirtyRect renderFrame(DottieCanvas& spr, const PersonalityOutput& p, const SensorSnapshot& snap,
                          const DottieConfig& cfg, bool isNight, uint32_t nowMs,
                          GifPlayer* gifPlayer = nullptr);
    DirtyRect renderFrame(DottieCanvas& spr, const PersonalityOutput& p, const SensorSnapshot& snap,
                          const ObdSnapshot& obd, const DottieConfig& cfg, bool isNight, uint32_t nowMs,
                          GifPlayer* gifPlayer = nullptr, const VisualOverlayState* overlay = nullptr);

private:
    bool hudCacheValid_ = false;
    uint32_t lastLayoutSig_ = 0;
    uint32_t lastRingSig_ = 0;
    bool lastGifSpeedPill_ = false;
    bool lastFrameWasGif_ = false;
    bool lastFrameWasMiniGif_ = false;
    uint16_t lastMiniGifBg_ = 0;
};
