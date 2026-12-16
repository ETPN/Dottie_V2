#include "DisplayManager.h"

#include <Arduino.h>
#include <algorithm>
#include <cmath>

#ifndef DOTTIE_BOARD_S3_185
// platformio.ini defines TFT_* pin macros for TFT_eSPI; undefine them before Pins.h
#undef TFT_SCLK
#undef TFT_MOSI
#undef TFT_CS
#undef TFT_DC
#undef TFT_RST
#include "Pins.h"

bool DisplayManager::begin(uint8_t rotation, uint8_t brightness) {
    tft_.init();
    setRotation(rotation);
    tft_.fillScreen(TFT_BLACK);

    ledcSetup(kBacklightChannel, kBacklightFreqHz, kBacklightResolutionBits);
    ledcAttachPin(Pins::TFT_BLK, kBacklightChannel);
    backlightReady_ = true;
    setBrightness(brightness);

    sprite_.setColorDepth(8);
    void* buf = sprite_.createSprite(tft_.width(), tft_.height());
    spriteCreated_ = (buf != nullptr);
    if (!spriteCreated_) {
        return false;
    }

    sprite_.fillSprite(TFT_BLACK);

    static constexpr uint8_t kBlueLut[4] = {0u, 11u, 21u, 31u};
    for (int c = 0; c < 256; ++c) {
        const uint8_t msb = static_cast<uint8_t>(((c & 0x1C) >> 2) | ((c & 0xC0) >> 3) | (c & 0xE0));
        const uint8_t lsb = static_cast<uint8_t>(((c & 0x1C) << 3) | kBlueLut[c & 0x03]);
        rgb332Lut_[c] = static_cast<uint16_t>(msb) | (static_cast<uint16_t>(lsb) << 8);
    }
    for (int y = 0; y < 240; ++y) {
        const int dy = y - 120;
        const int rem = 120 * 120 - dy * dy;
        circleHalfW_[y] = (rem > 0) ? static_cast<int16_t>(std::ceil(std::sqrt(static_cast<float>(rem)))) : 0;
    }
    return true;
}

DottieCanvas& DisplayManager::canvas() {
    return canvas_;
}

void DisplayManager::pushRectLut(int16_t x, int16_t y, int16_t w, int16_t h) {
    const uint8_t* ptr8 = static_cast<const uint8_t*>(sprite_.getPointer());
    if (ptr8 == nullptr || w <= 0 || h <= 0) {
        return;
    }
    const int16_t sw = sprite_.width();
    const int16_t sh = sprite_.height();
    const int16_t x0 = std::max<int16_t>(0, x);
    const int16_t y0 = std::max<int16_t>(0, y);
    const int16_t x1 = std::min<int16_t>(sw, x + w);
    const int16_t y1 = std::min<int16_t>(sh, y + h);
    const int16_t cw = x1 - x0;
    const int16_t ch = y1 - y0;
    if (cw <= 0 || ch <= 0) {
        return;
    }
    uint16_t lineBuf[240];
    tft_.setAddrWindow(x0, y0, cw, ch);
    for (int16_t row = y0; row < y1; ++row) {
        const uint8_t* src = ptr8 + row * sw + x0;
        for (int16_t col = 0; col < cw; ++col) {
            lineBuf[col] = rgb332Lut_[src[col]];
        }
        tft_.pushPixels(lineBuf, static_cast<uint32_t>(cw));
    }
}

void DisplayManager::pushCircleFrameLut() {
    const uint8_t* ptr8 = static_cast<const uint8_t*>(sprite_.getPointer());
    if (ptr8 == nullptr) {
        return;
    }
    const int16_t sw = sprite_.width();
    const int16_t sh = std::min<int16_t>(240, sprite_.height());
    uint16_t lineBuf[240];
    for (int16_t y = 0; y < sh; ++y) {
        const int16_t hw = circleHalfW_[y];
        if (hw <= 0) {
            continue;
        }
        const int16_t x0 = std::max<int16_t>(0, 120 - hw);
        const int16_t x1 = std::min<int16_t>(sw, 120 + hw);
        const int16_t cw = x1 - x0;
        if (cw <= 0) {
            continue;
        }
        const uint8_t* src = ptr8 + y * sw + x0;
        for (int16_t col = 0; col < cw; ++col) {
            lineBuf[col] = rgb332Lut_[src[col]];
        }
        tft_.setAddrWindow(x0, y, cw, 1);
        tft_.pushPixels(lineBuf, static_cast<uint32_t>(cw));
    }
}

void DisplayManager::pushRingBandLut(int16_t rIn, int16_t rOut) {
    const uint8_t* ptr8 = static_cast<const uint8_t*>(sprite_.getPointer());
    if (ptr8 == nullptr || rOut <= 0) {
        return;
    }
    const int16_t safeIn = std::max<int16_t>(0, rIn);
    const int16_t safeOut = std::min<int16_t>(120, rOut);
    if (safeIn != cachedRingIn_ || safeOut != cachedRingOut_) {
        cachedRingIn_ = safeIn;
        cachedRingOut_ = safeOut;
        for (int y = 0; y < 240; ++y) {
            const int dy = y - 120;
            const int dy2 = dy * dy;
            const int outRem = safeOut * safeOut - dy2;
            const int inRem = safeIn * safeIn - dy2;
            ringOutHalfW_[y] = (outRem > 0) ? static_cast<int16_t>(std::ceil(std::sqrt(static_cast<float>(outRem)))) : 0;
            ringInHalfW_[y] = (inRem > 0) ? static_cast<int16_t>(std::floor(std::sqrt(static_cast<float>(inRem)))) : 0;
        }
    }
    const int16_t sw = sprite_.width();
    const int16_t sh = std::min<int16_t>(240, sprite_.height());
    uint16_t lineBuf[240];
    for (int16_t y = 0; y < sh; ++y) {
        const int16_t hwOut = ringOutHalfW_[y];
        if (hwOut <= 0) {
            continue;
        }
        const int16_t hwIn = ringInHalfW_[y];
        if (hwIn <= 0) {
            const int16_t x0 = std::max<int16_t>(0, 120 - hwOut);
            const int16_t x1 = std::min<int16_t>(sw, 120 + hwOut);
            const int16_t cw = x1 - x0;
            if (cw > 0) {
                const uint8_t* src = ptr8 + y * sw + x0;
                for (int16_t col = 0; col < cw; ++col) {
                    lineBuf[col] = rgb332Lut_[src[col]];
                }
                tft_.setAddrWindow(x0, y, cw, 1);
                tft_.pushPixels(lineBuf, static_cast<uint32_t>(cw));
            }
        } else {
            const int16_t lx0 = std::max<int16_t>(0, 120 - hwOut);
            const int16_t lx1 = std::min<int16_t>(sw, 120 - hwIn);
            const int16_t lcw = lx1 - lx0;
            if (lcw > 0) {
                const uint8_t* src = ptr8 + y * sw + lx0;
                for (int16_t col = 0; col < lcw; ++col) {
                    lineBuf[col] = rgb332Lut_[src[col]];
                }
                tft_.setAddrWindow(lx0, y, lcw, 1);
                tft_.pushPixels(lineBuf, static_cast<uint32_t>(lcw));
            }
            const int16_t rx0 = std::max<int16_t>(0, 120 + hwIn);
            const int16_t rx1 = std::min<int16_t>(sw, 120 + hwOut);
            const int16_t rcw = rx1 - rx0;
            if (rcw > 0) {
                const uint8_t* src = ptr8 + y * sw + rx0;
                for (int16_t col = 0; col < rcw; ++col) {
                    lineBuf[col] = rgb332Lut_[src[col]];
                }
                tft_.setAddrWindow(rx0, y, rcw, 1);
                tft_.pushPixels(lineBuf, static_cast<uint32_t>(rcw));
            }
        }
    }
}

void DisplayManager::pushFrame() {
    if (!spriteCreated_) {
        return;
    }
    const bool oldSwap = tft_.getSwapBytes();
    tft_.startWrite();
    tft_.setSwapBytes(false);
    pushCircleFrameLut();
    tft_.setSwapBytes(oldSwap);
    tft_.endWrite();
}

void DisplayManager::pushRegion(int16_t x, int16_t y, int16_t w, int16_t h) {
    if (!spriteCreated_) {
        return;
    }
    const bool oldSwap = tft_.getSwapBytes();
    tft_.startWrite();
    tft_.setSwapBytes(false);
    pushRectLut(x, y, w, h);
    tft_.setSwapBytes(oldSwap);
    tft_.endWrite();
}

void DisplayManager::pushDirty(const DirtyRect& dirty) {
    if (!spriteCreated_ || dirty.skipPush) {
        return;
    }
    const bool oldSwap = tft_.getSwapBytes();
    tft_.startWrite();
    tft_.setSwapBytes(false);
    if (dirty.fullScreen) {
        pushCircleFrameLut();
    } else {
        if (dirty.w > 0 && dirty.h > 0) {
            pushRectLut(dirty.x, dirty.y, dirty.w, dirty.h);
        }
        if (dirty.pushRing) {
            pushRingBandLut(dirty.ringInnerR, dirty.ringOuterR);
        }
    }
    tft_.setSwapBytes(oldSwap);
    tft_.endWrite();
}

void DisplayManager::setBrightness(uint8_t level) {
    if (backlightReady_) {
        ledcWrite(kBacklightChannel, level);
    }
}

void DisplayManager::setRotation(uint8_t rotation) {
    const uint8_t clamped = static_cast<uint8_t>(rotation & 0x03u);
    tft_.setRotation(clamped);
}

void DisplayManager::setScreenOff(bool off, uint8_t restoreBrightness) {
    if (off) {
        setBrightness(0);
        if (spriteCreated_) {
            sprite_.fillSprite(TFT_BLACK);
            sprite_.pushSprite(0, 0);
        }
    } else {
        setBrightness(restoreBrightness);
    }
}

#else

#include "BoardS3_185.h"
#include "Pins.h"

bool DisplayManager::begin(uint8_t rotation, uint8_t brightness) {
    BoardS3::initExpanderAndResetLcd();

    ledcSetup(kBacklightChannel, kBacklightFreqHz, kBacklightResolutionBits);
    ledcAttachPin(Pins::TFT_BLK, kBacklightChannel);
    backlightReady_ = true;
    setBrightness(0);

    bus_ = new Arduino_ESP32QSPI(
        Pins::LCD_CS,
        Pins::LCD_SCK,
        Pins::LCD_D0,
        Pins::LCD_D1,
        Pins::LCD_D2,
        Pins::LCD_D3,
        false);
    panel_ = new Arduino_ST77916(bus_, -1, 0, true, 360, 360);
    fb_ = new Arduino_Canvas(360, 360, panel_);

    if (!fb_->begin(60000000)) {
        delete fb_;
        fb_ = nullptr;
        delete panel_;
        panel_ = nullptr;
        delete bus_;
        bus_ = nullptr;
        spriteCreated_ = false;
        return false;
    }

    panel_->setRotation(static_cast<uint8_t>(rotation & 0x03u));
    fb_->setRotation(0);
    canvas_.attach(fb_);
    spriteCreated_ = true;
    fb_->fillScreen(BLACK);
    fb_->flush();
    setBrightness(brightness);
    return true;
}

DottieCanvas& DisplayManager::canvas() {
    return canvas_;
}

void DisplayManager::pushFrame() {
    if (spriteCreated_ && fb_ != nullptr) {
        fb_->flush();
    }
}

void DisplayManager::pushRegion(int16_t x, int16_t y, int16_t w, int16_t h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    pushFrame();
}

void DisplayManager::pushDirty(const DirtyRect& dirty) {
    if (!dirty.skipPush) {
        pushFrame();
    }
}

void DisplayManager::setBrightness(uint8_t level) {
    if (backlightReady_) {
        ledcWrite(kBacklightChannel, level);
    }
}

void DisplayManager::setRotation(uint8_t rotation) {
    if (panel_ != nullptr) {
        panel_->setRotation(static_cast<uint8_t>(rotation & 0x03u));
    }
    if (fb_ != nullptr) {
        fb_->setRotation(0);
    }
}

void DisplayManager::setScreenOff(bool off, uint8_t restoreBrightness) {
    if (off) {
        setBrightness(0);
        if (spriteCreated_ && fb_ != nullptr) {
            fb_->fillScreen(BLACK);
            fb_->flush();
        }
    } else {
        setBrightness(restoreBrightness);
    }
}

#endif
