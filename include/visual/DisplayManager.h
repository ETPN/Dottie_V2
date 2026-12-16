#pragma once

#include <cstdint>

#include "DottieCanvas.h"
#include "Renderer.h"

class DisplayManager {
public:
    bool begin(uint8_t rotation, uint8_t brightness);
    DottieCanvas& canvas();
    void pushFrame();
    void pushRegion(int16_t x, int16_t y, int16_t w, int16_t h);
    void pushDirty(const DirtyRect& dirty);
    void setBrightness(uint8_t level);
    void setRotation(uint8_t rotation);
    void setScreenOff(bool off, uint8_t restoreBrightness);

private:
    static constexpr uint8_t kBacklightChannel = 0;
    static constexpr uint32_t kBacklightFreqHz = 5000;
    static constexpr uint8_t kBacklightResolutionBits = 8;

#ifndef DOTTIE_BOARD_S3_185
    void pushRectLut(int16_t x, int16_t y, int16_t w, int16_t h);
    void pushCircleFrameLut();
    void pushRingBandLut(int16_t rIn, int16_t rOut);

    TFT_eSPI tft_{};
    TFT_eSprite sprite_{&tft_};
    DottieCanvas canvas_{sprite_};
    uint16_t rgb332Lut_[256]{};
    int16_t circleHalfW_[240]{};
    int16_t ringInHalfW_[240]{};
    int16_t ringOutHalfW_[240]{};
    int16_t cachedRingIn_ = -1;
    int16_t cachedRingOut_ = -1;
#else
    Arduino_DataBus* bus_ = nullptr;
    Arduino_GFX* panel_ = nullptr;
    Arduino_Canvas* fb_ = nullptr;
    DottieCanvas canvas_{};
#endif

    bool spriteCreated_ = false;
    bool backlightReady_ = false;
};
