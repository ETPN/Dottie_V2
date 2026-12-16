#ifndef DOTTIE_NATIVE_TEST

#include "../../include/visual/GifPlayer.h"

#include <LittleFS.h>
#ifndef DOTTIE_BOARD_S3_185
#include <SD.h>
#else
#include <SD_MMC.h>
#endif
#include <algorithm>
#include <cstring>

#ifdef TFT_SCLK
#undef TFT_SCLK
#endif
#ifdef TFT_MOSI
#undef TFT_MOSI
#endif
#ifdef TFT_CS
#undef TFT_CS
#endif
#ifdef TFT_DC
#undef TFT_DC
#endif
#ifdef TFT_RST
#undef TFT_RST
#endif

#include "GifSlot.h"
#include "Pins.h"

namespace {

struct GifDrawContext {
    DottieCanvas* spr;
    uint16_t bgColor;
    int16_t canvasH;
    bool curDispose2;
    int16_t curX;
    int16_t curY;
    int16_t curW;
    int16_t curH;
    bool useRegion;
    int16_t dstX;
    int16_t dstY;
    int16_t dstW;
    int16_t dstH;
    bool circularMask;
};

fs::File* gActiveFile = nullptr;
fs::FS* gActiveFs = nullptr;
GifDrawContext gDrawCtx{nullptr, 0, 240, false, 0, 0, 0, 0, false, 0, 0, 0, 0, false};

void* gifOpenFile(const char* filename, int32_t* pFileSize) {
    if (gActiveFile == nullptr || gActiveFs == nullptr) {
        return nullptr;
    }
    *gActiveFile = gActiveFs->open(filename, "r");
    if (!*gActiveFile) {
        return nullptr;
    }
    *pFileSize = static_cast<int32_t>(gActiveFile->size());
    return static_cast<void*>(gActiveFile);
}

void gifCloseFile(void* pHandle) {
    fs::File* f = static_cast<fs::File*>(pHandle);
    if (f != nullptr && *f) {
        f->close();
    }
}

int32_t gifReadFile(GIFFILE* pFile, uint8_t* pBuf, int32_t iLen) {
    fs::File* f = static_cast<fs::File*>(pFile->fHandle);
    if (f == nullptr || !*f) {
        return 0;
    }
    int32_t bytesToRead = iLen;
    if ((pFile->iSize - pFile->iPos) < bytesToRead) {
        bytesToRead = pFile->iSize - pFile->iPos;
    }
    if (bytesToRead <= 0) {
        return 0;
    }
    const int32_t bytesRead = static_cast<int32_t>(f->read(pBuf, static_cast<size_t>(bytesToRead)));
    pFile->iPos = static_cast<int32_t>(f->position());
    return bytesRead;
}

int32_t gifSeekFile(GIFFILE* pFile, int32_t iPosition) {
    fs::File* f = static_cast<fs::File*>(pFile->fHandle);
    if (f == nullptr || !*f) {
        return 0;
    }
    f->seek(static_cast<uint32_t>(iPosition));
    pFile->iPos = static_cast<int32_t>(f->position());
    return pFile->iPos;
}

void gifDrawCallback(GIFDRAW* pDraw) {
    DottieCanvas* spr = gDrawCtx.spr;
    if (spr == nullptr || pDraw == nullptr || pDraw->pPixels == nullptr || pDraw->pPalette == nullptr) {
        return;
    }

    const bool hasTrans = (pDraw->ucHasTransparency != 0);
    const uint8_t transIdx = pDraw->ucTransparent;

    if (gDrawCtx.useRegion) {
        const int16_t canvasW = std::max<int16_t>(1, static_cast<int16_t>(pDraw->iCanvasWidth));
        const int16_t canvasH = std::max<int16_t>(1, gDrawCtx.canvasH);
        int16_t fitW = gDrawCtx.dstW;
        int16_t fitH = gDrawCtx.dstH;
        if (static_cast<int32_t>(canvasW) * gDrawCtx.dstH >= static_cast<int32_t>(gDrawCtx.dstW) * canvasH) {
            fitH = std::max<int16_t>(1, static_cast<int16_t>((static_cast<int32_t>(gDrawCtx.dstW) * canvasH) / canvasW));
        } else {
            fitW = std::max<int16_t>(1, static_cast<int16_t>((static_cast<int32_t>(gDrawCtx.dstH) * canvasW) / canvasH));
        }
        const int16_t fitX = gDrawCtx.dstX + (gDrawCtx.dstW - fitW) / 2;
        const int16_t fitY = gDrawCtx.dstY + (gDrawCtx.dstH - fitH) / 2;

        if (pDraw->y == 0) {
            gDrawCtx.curDispose2 = (pDraw->ucDisposalMethod == 2);
            const int16_t ox0 = static_cast<int16_t>((static_cast<int32_t>(pDraw->iX) * fitW + canvasW - 1) / canvasW);
            const int16_t ox1 = static_cast<int16_t>((static_cast<int32_t>(pDraw->iX + pDraw->iWidth) * fitW + canvasW - 1) / canvasW);
            const int16_t oy0 = static_cast<int16_t>((static_cast<int32_t>(pDraw->iY) * fitH + canvasH - 1) / canvasH);
            const int16_t oy1 = static_cast<int16_t>((static_cast<int32_t>(pDraw->iY + pDraw->iHeight) * fitH + canvasH - 1) / canvasH);
            const int16_t rx0 = std::max<int16_t>(gDrawCtx.dstX, static_cast<int16_t>(fitX + ox0));
            const int16_t rx1 = std::min<int16_t>(static_cast<int16_t>(gDrawCtx.dstX + gDrawCtx.dstW), static_cast<int16_t>(fitX + ox1));
            const int16_t ry0 = std::max<int16_t>(gDrawCtx.dstY, static_cast<int16_t>(fitY + oy0));
            const int16_t ry1 = std::min<int16_t>(static_cast<int16_t>(gDrawCtx.dstY + gDrawCtx.dstH), static_cast<int16_t>(fitY + oy1));
            gDrawCtx.curX = rx0;
            gDrawCtx.curY = ry0;
            gDrawCtx.curW = std::max<int16_t>(0, static_cast<int16_t>(rx1 - rx0));
            gDrawCtx.curH = std::max<int16_t>(0, static_cast<int16_t>(ry1 - ry0));
        }

        const int32_t srcY = static_cast<int32_t>(pDraw->iY) + static_cast<int32_t>(pDraw->y);
        int16_t oyStart = static_cast<int16_t>((srcY * fitH + canvasH - 1) / canvasH);
        int16_t oyEnd = static_cast<int16_t>(((srcY + 1) * fitH + canvasH - 1) / canvasH);
        oyStart = std::max<int16_t>(0, std::min<int16_t>(fitH, oyStart));
        oyEnd = std::max<int16_t>(0, std::min<int16_t>(fitH, oyEnd));
        if (oyStart >= oyEnd) {
            return;
        }

        spr->blitRegionRow(fitX, fitY, fitW, fitH, canvasW,
                           static_cast<int16_t>(pDraw->iX), static_cast<int16_t>(pDraw->iWidth),
                           oyStart, oyEnd, pDraw->pPixels, pDraw->pPalette, hasTrans, transIdx,
                           gDrawCtx.circularMask, gDrawCtx.dstX, gDrawCtx.dstY, gDrawCtx.dstW, gDrawCtx.dstH);
        return;
    }

    const int16_t sprW = spr->width();
    const int16_t sprH = spr->height();
    const int16_t canvasH = std::max<int16_t>(1, gDrawCtx.canvasH);
    const int16_t scaleX = std::max<int16_t>(1, sprW / std::max<int>(1, pDraw->iCanvasWidth));
    const int16_t scaleY = std::max<int16_t>(1, sprH / canvasH);
    const int16_t scale = std::min<int16_t>(scaleX, scaleY);

    const int16_t originX = (sprW - pDraw->iCanvasWidth * scale) / 2;
    const int16_t originY = (sprH - canvasH * scale) / 2;
    const int16_t dy = originY + (pDraw->iY + pDraw->y) * scale;

    if (dy + scale <= 0 || dy >= sprH) {
        return;
    }

    if (pDraw->y == 0) {
        gDrawCtx.curDispose2 = (pDraw->ucDisposalMethod == 2);
        gDrawCtx.curX = originX + static_cast<int16_t>(pDraw->iX) * scale;
        gDrawCtx.curY = originY + static_cast<int16_t>(pDraw->iY) * scale;
        gDrawCtx.curW = static_cast<int16_t>(pDraw->iWidth) * scale;
        gDrawCtx.curH = static_cast<int16_t>(pDraw->iHeight) * scale;
    }

    spr->blitScaledRow(originX + static_cast<int16_t>(pDraw->iX) * scale, dy, scale,
                       pDraw->pPixels, static_cast<int16_t>(pDraw->iWidth),
                       pDraw->pPalette, hasTrans, transIdx);
}

}  // namespace

bool GifPlayer::begin() {
    littleFsReady_ = LittleFS.begin(true);
    if (littleFsReady_ && !LittleFS.exists("/gifs")) {
        LittleFS.mkdir("/gifs");
    }

#ifndef DOTTIE_BOARD_S3_185
    sdSpi_.begin(Pins::SD_SCK, Pins::SD_MISO, Pins::SD_MOSI, Pins::SD_CS);
    if (SD.begin(Pins::SD_CS, sdSpi_, 16000000) && SD.cardType() != CARD_NONE) {
        if (!SD.exists("/gifs")) {
            SD.mkdir("/gifs");
        }
        sdPresent_ = true;
        activeFs_ = &SD;
    } else {
        SD.end();
        sdPresent_ = false;
        activeFs_ = littleFsReady_ ? static_cast<fs::FS*>(&LittleFS) : nullptr;
    }
#else
    SD_MMC.setPins(Pins::SD_MMC_CLK, Pins::SD_MMC_CMD, Pins::SD_MMC_D0);
    if (SD_MMC.begin("/sdcard", true) && SD_MMC.cardType() != CARD_NONE) {
        if (!SD_MMC.exists("/gifs")) {
            SD_MMC.mkdir("/gifs");
        }
        sdPresent_ = true;
        activeFs_ = &SD_MMC;
    } else {
        SD_MMC.end();
        sdPresent_ = false;
        activeFs_ = littleFsReady_ ? static_cast<fs::FS*>(&LittleFS) : nullptr;
    }
#endif

    gif_.begin(LITTLE_ENDIAN_PIXELS);
    gActiveFile = &file_;
    gActiveFs = activeFs_;
    fsReady_ = (activeFs_ != nullptr);
    return fsReady_;
}

uint64_t GifPlayer::totalBytes() const {
    if (sdPresent_) {
#ifndef DOTTIE_BOARD_S3_185
        return SD.totalBytes();
#else
        return SD_MMC.totalBytes();
#endif
    }
    return littleFsReady_ ? static_cast<uint64_t>(LittleFS.totalBytes()) : 0ull;
}

uint64_t GifPlayer::usedBytes() const {
    if (sdPresent_) {
#ifndef DOTTIE_BOARD_S3_185
        return SD.usedBytes();
#else
        return SD_MMC.usedBytes();
#endif
    }
    return littleFsReady_ ? static_cast<uint64_t>(LittleFS.usedBytes()) : 0ull;
}

void GifPlayer::closeActive() {
    if (activeOpen_) {
        gif_.close();
        activeOpen_ = false;
    }
    if (file_) {
        file_.close();
    }
    loopPending_ = false;
    prevDispose2_ = false;
    prevDispX_ = 0;
    prevDispY_ = 0;
    prevDispW_ = 0;
    prevDispH_ = 0;
    activePath_[0] = '\0';
    lastRegionMode_ = false;
    cachedValid_ = false;
    cachedMissing_ = false;
    cachedPack_[0] = '\0';
    cachedSlot_[0] = '\0';
    cachedPath_[0] = '\0';
    lastRegionMode_ = false;
}

bool GifPlayer::openPath(const char* path) {
    if (activeOpen_) {
        gif_.close();
        activeOpen_ = false;
    }
    if (file_) {
        file_.close();
    }
    loopPending_ = false;
    prevDispose2_ = false;
    prevDispX_ = 0;
    prevDispY_ = 0;
    prevDispW_ = 0;
    prevDispH_ = 0;
    activePath_[0] = '\0';
    lastRegionMode_ = false;

    gActiveFile = &file_;
    gActiveFs = activeFs_;
    if (gActiveFs == nullptr || !gif_.open(path, gifOpenFile, gifCloseFile, gifReadFile, gifSeekFile, gifDrawCallback)) {
        if (file_) {
            file_.close();
        }
        return false;
    }
    std::strncpy(activePath_, path, sizeof(activePath_) - 1);
    activePath_[sizeof(activePath_) - 1] = '\0';
    activeOpen_ = true;
    return true;
}

bool GifPlayer::renderToSprite(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                               const char* activePack, bool* outFrameDrawn) {
    return renderInternal(spr, primarySlot, bgColor, nowMs, activePack, nullptr, false, outFrameDrawn);
}

bool GifPlayer::renderToRegion(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                               const GifTargetRect& rect, const char* activePack,
                               bool forceRedraw, bool* outFrameDrawn) {
    return renderInternal(spr, primarySlot, bgColor, nowMs, activePack, &rect, forceRedraw, outFrameDrawn);
}

bool GifPlayer::renderInternal(DottieCanvas& spr, const char* primarySlot, uint16_t bgColor, uint32_t nowMs,
                               const char* activePack, const GifTargetRect* region, bool forceRedraw,
                               bool* outFrameDrawn) {
    if (outFrameDrawn != nullptr) {
        *outFrameDrawn = false;
    }
    if (!fsReady_ || activeFs_ == nullptr || primarySlot == nullptr) {
        return false;
    }

    char targetPath[64]{};
    const char* safePack = (activePack != nullptr && GifSlot::isValidPackId(activePack)) ? activePack : "";
    const bool cacheHit = cachedValid_ &&
                          (std::strcmp(cachedPack_, safePack) == 0) &&
                          (std::strcmp(cachedSlot_, primarySlot) == 0);
    if (cacheHit) {
        if (cachedMissing_) {
            return false;
        }
        std::strncpy(targetPath, cachedPath_, sizeof(targetPath) - 1);
        targetPath[sizeof(targetPath) - 1] = '\0';
    } else {
        char candidate[64];
        const bool isDanceVariant = (std::strcmp(primarySlot, "dance2") == 0) ||
                                    (std::strcmp(primarySlot, "dance3") == 0);
        if (safePack[0] != '\0') {
            GifSlot::formatPackGifPath(safePack, primarySlot, candidate, sizeof(candidate));
            if (candidate[0] != '\0' && activeFs_->exists(candidate)) {
                std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
            } else if (isDanceVariant) {
                GifSlot::formatPackGifPath(safePack, "dance", candidate, sizeof(candidate));
                if (candidate[0] != '\0' && activeFs_->exists(candidate)) {
                    std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
                }
            }
            if (targetPath[0] == '\0') {
                GifSlot::formatPackGifPath(safePack, "idle", candidate, sizeof(candidate));
                if (candidate[0] != '\0' && activeFs_->exists(candidate)) {
                    std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
                }
            }
        }

        if (targetPath[0] == '\0') {
            GifSlot::formatGifPath(primarySlot, candidate, sizeof(candidate));
            if (candidate[0] != '\0' && activeFs_->exists(candidate)) {
                std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
            } else if (sdPresent_ && GifSlot::isValidSlotName(primarySlot)) {
                std::snprintf(candidate, sizeof(candidate), "/%s.gif", primarySlot);
                if (activeFs_->exists(candidate)) {
                    std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
                }
            }
        }

        if (targetPath[0] == '\0' && isDanceVariant) {
            GifSlot::formatGifPath("dance", candidate, sizeof(candidate));
            if (candidate[0] != '\0' && activeFs_->exists(candidate)) {
                std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
            } else if (sdPresent_ && activeFs_->exists("/dance.gif")) {
                std::strncpy(targetPath, "/dance.gif", sizeof(targetPath) - 1);
            }
        }

        if (targetPath[0] == '\0') {
            GifSlot::formatGifPath("idle", candidate, sizeof(candidate));
            if (candidate[0] != '\0' && activeFs_->exists(candidate)) {
                std::strncpy(targetPath, candidate, sizeof(targetPath) - 1);
            } else if (sdPresent_ && activeFs_->exists("/idle.gif")) {
                std::strncpy(targetPath, "/idle.gif", sizeof(targetPath) - 1);
            }
        }

        std::strncpy(cachedPack_, safePack, sizeof(cachedPack_) - 1);
        cachedPack_[sizeof(cachedPack_) - 1] = '\0';
        std::strncpy(cachedSlot_, primarySlot, sizeof(cachedSlot_) - 1);
        cachedSlot_[sizeof(cachedSlot_) - 1] = '\0';
        cachedValid_ = true;
        if (targetPath[0] == '\0') {
            cachedMissing_ = true;
            cachedPath_[0] = '\0';
            if (activeOpen_) {
                gif_.close();
                activeOpen_ = false;
            }
            if (file_) {
                file_.close();
            }
            activePath_[0] = '\0';
            return false;
        }
        cachedMissing_ = false;
        std::strncpy(cachedPath_, targetPath, sizeof(cachedPath_) - 1);
        cachedPath_[sizeof(cachedPath_) - 1] = '\0';
    }

    auto clearTarget = [&]() {
        if (region != nullptr) {
            spr.fillRect(region->x, region->y, region->w, region->h, bgColor);
        } else {
            spr.fillSprite(bgColor);
        }
    };

    const bool viewportChanged = (region != nullptr)
                                   ? (!lastRegionMode_ || lastRegX_ != region->x || lastRegY_ != region->y ||
                                      lastRegW_ != region->w || lastRegH_ != region->h ||
                                      lastRegCirc_ != region->circularMask)
                                   : lastRegionMode_;

    const bool switching = !activeOpen_ || (std::strcmp(activePath_, targetPath) != 0);
    if (switching) {
        if (!openPath(targetPath)) {
            return false;
        }
        clearTarget();
    } else if (viewportChanged || forceRedraw) {
        gif_.reset();
        loopPending_ = false;
        prevDispose2_ = false;
        clearTarget();
    } else if (static_cast<uint32_t>(nowMs - lastFrameMs_) < nextDelayMs_) {
        return true;
    }

    if (loopPending_) {
        gif_.reset();
        loopPending_ = false;
        prevDispose2_ = false;
        clearTarget();
    } else if (prevDispose2_ && prevDispW_ > 0 && prevDispH_ > 0) {
        spr.fillRect(prevDispX_, prevDispY_, prevDispW_, prevDispH_, bgColor);
        prevDispose2_ = false;
    }

    gDrawCtx.spr = &spr;
    gDrawCtx.bgColor = bgColor;
    gDrawCtx.canvasH = static_cast<int16_t>(gif_.getCanvasHeight());
    gDrawCtx.curDispose2 = false;
    gDrawCtx.curX = 0;
    gDrawCtx.curY = 0;
    gDrawCtx.curW = 0;
    gDrawCtx.curH = 0;
    if (region != nullptr) {
        gDrawCtx.useRegion = true;
        gDrawCtx.dstX = region->x;
        gDrawCtx.dstY = region->y;
        gDrawCtx.dstW = region->w;
        gDrawCtx.dstH = region->h;
        gDrawCtx.circularMask = region->circularMask;
    } else {
        gDrawCtx.useRegion = false;
        gDrawCtx.dstX = 0;
        gDrawCtx.dstY = 0;
        gDrawCtx.dstW = 0;
        gDrawCtx.dstH = 0;
        gDrawCtx.circularMask = false;
    }

    int delayMs = 60;
    int rc = gif_.playFrame(false, &delayMs);
    if (rc == 0) {
        if (gif_.getLastError() == GIF_SUCCESS) {
            loopPending_ = true;
        } else {
            gif_.reset();
            clearTarget();
            rc = gif_.playFrame(false, &delayMs);
            if (rc == 0 && gif_.getLastError() == GIF_SUCCESS) {
                loopPending_ = true;
            } else if (rc <= 0) {
                gDrawCtx.spr = nullptr;
                closeActive();
                return false;
            }
        }
    }
    gDrawCtx.spr = nullptr;

    if (rc < 0) {
        closeActive();
        return false;
    }

    if (region != nullptr) {
        lastRegionMode_ = true;
        lastRegX_ = region->x;
        lastRegY_ = region->y;
        lastRegW_ = region->w;
        lastRegH_ = region->h;
        lastRegCirc_ = region->circularMask;
    } else {
        lastRegionMode_ = false;
    }

    prevDispose2_ = gDrawCtx.curDispose2;
    prevDispX_ = gDrawCtx.curX;
    prevDispY_ = gDrawCtx.curY;
    prevDispW_ = gDrawCtx.curW;
    prevDispH_ = gDrawCtx.curH;

    if (delayMs < 20) {
        delayMs = 20;
    } else if (delayMs > 2000) {
        delayMs = 2000;
    }
    lastFrameMs_ = nowMs;
    nextDelayMs_ = static_cast<uint32_t>(delayMs);
    if (outFrameDrawn != nullptr) {
        *outFrameDrawn = true;
    }
    return true;
}

#endif
