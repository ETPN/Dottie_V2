#pragma once

#include <cstdint>

struct GifTargetRect {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
    bool circularMask;
};

#ifndef DOTTIE_NATIVE_TEST

#include <AnimatedGIF.h>
#include <FS.h>
#ifndef DOTTIE_BOARD_S3_185
#include <SPI.h>
#endif
#include <cstdint>

#include "DottieCanvas.h"

class GifPlayer {
public:
    bool begin();
    void closeActive();
    bool renderToSprite(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                        const char* activePack = "", bool* outFrameDrawn = nullptr);
    bool renderToRegion(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                        const GifTargetRect& rect, const char* activePack = "",
                        bool forceRedraw = false, bool* outFrameDrawn = nullptr);
    bool isActive() const { return activeOpen_; }

    fs::FS* storageFs() const { return activeFs_; }
    bool isSdActive() const { return sdPresent_; }
    const char* storageName() const { return sdPresent_ ? "SD Card" : "LittleFS"; }
    uint64_t totalBytes() const;
    uint64_t usedBytes() const;

private:
    bool openPath(const char* path);
    bool renderInternal(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                        const char* activePack, const GifTargetRect* region, bool forceRedraw,
                        bool* outFrameDrawn);

    AnimatedGIF gif_;
#ifndef DOTTIE_BOARD_S3_185
    SPIClass sdSpi_{HSPI};
#endif
    fs::File file_;
    fs::FS* activeFs_ = nullptr;
    bool littleFsReady_ = false;
    bool sdPresent_ = false;
    bool fsReady_ = false;
    bool activeOpen_ = false;
    bool loopPending_ = false;
    bool prevDispose2_ = false;
    int16_t prevDispX_ = 0;
    int16_t prevDispY_ = 0;
    int16_t prevDispW_ = 0;
    int16_t prevDispH_ = 0;
    char activePath_[64]{};
    char cachedPack_[28]{};
    char cachedSlot_[16]{};
    char cachedPath_[64]{};
    bool cachedValid_ = false;
    bool cachedMissing_ = false;
    uint32_t lastFrameMs_ = 0;
    uint32_t nextDelayMs_ = 60;
    bool lastRegionMode_ = false;
    int16_t lastRegX_ = 0;
    int16_t lastRegY_ = 0;
    int16_t lastRegW_ = 0;
    int16_t lastRegH_ = 0;
    bool lastRegCirc_ = false;
};

#else

#include <cstring>
#include "DottieCanvas.h"

class GifPlayer {
public:
    void setMockFrameDelay(uint32_t delayMs) {
        mockDelayMs_ = delayMs;
        firstFrame_ = true;
    }
    void setMockAvailable(bool available) { mockAvailable_ = available; }
    bool renderToSprite(DottieCanvas& spr, const char*, uint16_t, uint32_t nowMs,
                        const char* = "", bool* outFrameDrawn = nullptr) {
        if (!mockAvailable_) {
            if (outFrameDrawn) *outFrameDrawn = false;
            return false;
        }
        const bool due = firstFrame_ || (static_cast<uint32_t>(nowMs - lastFrameMs_) >= mockDelayMs_);
        if (due) {
            firstFrame_ = false;
            lastFrameMs_ = nowMs;
            spr.fillSprite(0);
            for (int row = 0; row < 120; ++row) {
                spr.blitScaledRow(0, static_cast<int16_t>(row * 2), 2, nullptr, 120, nullptr, false, 0);
            }
            if (outFrameDrawn) *outFrameDrawn = true;
        } else {
            if (outFrameDrawn) *outFrameDrawn = false;
        }
        return true;
    }
    bool renderToRegion(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                        const GifTargetRect& rect, const char* activePack = "",
                        bool forceRedraw = false, bool* outFrameDrawn = nullptr) {
        ++lastRegionCallCount;
        lastRegionRect = rect;
        lastForceRedraw = forceRedraw;
        if (primarySlot != nullptr) {
            std::strncpy(lastSlot, primarySlot, sizeof(lastSlot) - 1);
            lastSlot[sizeof(lastSlot) - 1] = '\0';
        } else {
            lastSlot[0] = '\0';
        }
        if (activePack != nullptr) {
            std::strncpy(lastPack, activePack, sizeof(lastPack) - 1);
            lastPack[sizeof(lastPack) - 1] = '\0';
        } else {
            lastPack[0] = '\0';
        }
        if (!mockAvailable_) {
            if (outFrameDrawn) *outFrameDrawn = false;
            return false;
        }
        const bool due = firstFrame_ || forceRedraw || (static_cast<uint32_t>(nowMs - lastFrameMs_) >= mockDelayMs_);
        if (due) {
            if (firstFrame_ || forceRedraw) {
                spr.fillRect(rect.x, rect.y, rect.w, rect.h, bgColor);
            }
            firstFrame_ = false;
            lastFrameMs_ = nowMs;
            for (int16_t row = 0; row < rect.h; ++row) {
                spr.blitRegionRow(rect.x, rect.y, rect.w, rect.h, 120, 0, 120,
                                  row, static_cast<int16_t>(row + 1), nullptr, nullptr, false, 0,
                                  rect.circularMask, rect.x, rect.y, rect.w, rect.h);
            }
            if (outFrameDrawn) *outFrameDrawn = true;
        } else {
            if (outFrameDrawn) *outFrameDrawn = false;
        }
        return true;
    }

    uint32_t lastRegionCallCount = 0;
    GifTargetRect lastRegionRect{0, 0, 0, 0, false};
    bool lastForceRedraw = false;
    char lastSlot[24]{};
    char lastPack[32]{};

private:
    bool mockAvailable_ = true;
    bool firstFrame_ = true;
    uint32_t mockDelayMs_ = 115u;
    uint32_t lastFrameMs_ = 0u;
};

#endif
