#pragma once

#ifndef DOTTIE_NATIVE_TEST

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#ifndef DOTTIE_BOARD_S3_185

#include <TFT_eSPI.h>

class DottieCanvas {
public:
    explicit DottieCanvas(TFT_eSprite& spr) : spr_(spr) {}

    int16_t width() const { return spr_.width(); }
    int16_t height() const { return spr_.height(); }

    void fillSprite(uint16_t color) { spr_.fillSprite(color); }
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
        spr_.fillRect(x, y, w, h, color);
    }
    void drawPixel(int16_t x, int16_t y, uint16_t color) { spr_.drawPixel(x, y, color); }
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
        spr_.drawLine(x0, y0, x1, y1, color);
    }
    void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color) {
        spr_.fillTriangle(x0, y0, x1, y1, x2, y2, color);
    }
    void fillSmoothCircle(int16_t x, int16_t y, int16_t r, uint16_t fg, uint16_t bg) {
        (void)bg;
        if (r > 0) spr_.fillCircle(x, y, r, fg);
    }
    void fillSmoothRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t fg, uint16_t bg) {
        (void)bg;
        if (w > 0 && h > 0) spr_.fillRoundRect(x, y, w, h, std::max<int16_t>(0, r), fg);
    }
    void drawWideLine(float x0, float y0, float x1, float y1, float stroke, uint16_t fg, uint16_t bg) {
        (void)bg;
        const float r = std::max(0.5f, stroke * 0.5f);
        const int16_t capR = static_cast<int16_t>(std::floor(r));
        const float dx = x1 - x0;
        const float dy = y1 - y0;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.5f) {
            spr_.fillCircle(static_cast<int16_t>(std::lround(x0)), static_cast<int16_t>(std::lround(y0)),
                            std::max<int16_t>(1, capR), fg);
            return;
        }
        const float nx = (-dy / len) * r;
        const float ny = (dx / len) * r;
        const int16_t ax = static_cast<int16_t>(std::lround(x0 + nx));
        const int16_t ay = static_cast<int16_t>(std::lround(y0 + ny));
        const int16_t bx = static_cast<int16_t>(std::lround(x0 - nx));
        const int16_t by = static_cast<int16_t>(std::lround(y0 - ny));
        const int16_t cx = static_cast<int16_t>(std::lround(x1 + nx));
        const int16_t cy = static_cast<int16_t>(std::lround(y1 + ny));
        const int16_t dx2 = static_cast<int16_t>(std::lround(x1 - nx));
        const int16_t dy2 = static_cast<int16_t>(std::lround(y1 - ny));
        spr_.fillTriangle(ax, ay, bx, by, cx, cy, fg);
        spr_.fillTriangle(bx, by, dx2, dy2, cx, cy, fg);
        if (capR >= 1) {
            spr_.fillCircle(static_cast<int16_t>(std::lround(x0)), static_cast<int16_t>(std::lround(y0)), capR, fg);
            spr_.fillCircle(static_cast<int16_t>(std::lround(x1)), static_cast<int16_t>(std::lround(y1)), capR, fg);
        }
    }
    void blitScaledRow(int16_t originX, int16_t dy, int16_t scale, const uint8_t* pixels, int16_t count,
                       const uint16_t* palette, bool hasTrans, uint8_t transIdx) {
        if (pixels == nullptr || palette == nullptr || scale <= 0 || count <= 0) {
            return;
        }
        uint8_t* ptr8 = static_cast<uint8_t*>(spr_.getPointer());
        if (ptr8 == nullptr) {
            return;
        }
        const int16_t sprW = spr_.width();
        const int16_t sprH = spr_.height();
        if (dy + scale <= 0 || dy >= sprH) {
            return;
        }
        const int16_t yStart = std::max<int16_t>(0, dy);
        const int16_t yEnd = std::min<int16_t>(sprH, dy + scale);
        auto to332 = [](uint16_t c) -> uint8_t {
            return static_cast<uint8_t>(((c & 0xE000u) >> 8) | ((c & 0x0700u) >> 6) | ((c & 0x0018u) >> 3));
        };
        if (scale == 2 && originX >= 0 && (originX + count * 2) <= sprW) {
            uint8_t* row0 = ptr8 + yStart * sprW + originX;
            uint8_t* row1 = (yStart + 1 < yEnd) ? (row0 + sprW) : nullptr;
            for (int16_t i = 0; i < count; ++i) {
                const uint8_t idx = pixels[i];
                if (hasTrans && idx == transIdx) {
                    row0 += 2;
                    if (row1) row1 += 2;
                    continue;
                }
                const uint8_t c8 = to332(palette[idx]);
                row0[0] = c8;
                row0[1] = c8;
                row0 += 2;
                if (row1) {
                    row1[0] = c8;
                    row1[1] = c8;
                    row1 += 2;
                }
            }
            return;
        }
        for (int16_t i = 0; i < count; ++i) {
            const uint8_t idx = pixels[i];
            if (hasTrans && idx == transIdx) {
                continue;
            }
            const int16_t dx = originX + i * scale;
            const int16_t xStart = std::max<int16_t>(0, dx);
            const int16_t xEnd = std::min<int16_t>(sprW, dx + scale);
            if (xStart >= xEnd) {
                continue;
            }
            const uint8_t c8 = to332(palette[idx]);
            for (int16_t y = yStart; y < yEnd; ++y) {
                uint8_t* dst = ptr8 + y * sprW + xStart;
                for (int16_t x = xStart; x < xEnd; ++x) {
                    *dst++ = c8;
                }
            }
        }
    }
    void blitRegionRow(int16_t dstX, int16_t dstY, int16_t dstW, int16_t dstH,
                       int16_t srcCanvasW, int16_t srcX0, int16_t srcWidth,
                       int16_t oyStart, int16_t oyEnd,
                       const uint8_t* pixels, const uint16_t* palette,
                       bool hasTrans, uint8_t transIdx,
                       bool circularMask, int16_t clipX, int16_t clipY, int16_t clipW, int16_t clipH) {
        if (pixels == nullptr || palette == nullptr || dstW <= 0 || dstH <= 0 ||
            srcCanvasW <= 0 || srcWidth <= 0 || oyStart >= oyEnd) {
            return;
        }
        uint8_t* ptr8 = static_cast<uint8_t*>(spr_.getPointer());
        if (ptr8 == nullptr) {
            return;
        }
        const int16_t sprW = spr_.width();
        const int16_t sprH = spr_.height();

        int16_t oxStart = static_cast<int16_t>((static_cast<int32_t>(srcX0) * dstW + srcCanvasW - 1) / srcCanvasW);
        int16_t oxEnd = static_cast<int16_t>((static_cast<int32_t>(srcX0 + srcWidth) * dstW + srcCanvasW - 1) / srcCanvasW);
        oxStart = std::max<int16_t>(0, std::min<int16_t>(dstW, oxStart));
        oxEnd = std::max<int16_t>(0, std::min<int16_t>(dstW, oxEnd));
        if (dstX + oxStart < 0) {
            oxStart = static_cast<int16_t>(-dstX);
        }
        if (dstX + oxEnd > sprW) {
            oxEnd = static_cast<int16_t>(sprW - dstX);
        }
        if (oxStart >= oxEnd) {
            return;
        }

        const int16_t yStart = std::max<int16_t>(0, static_cast<int16_t>(dstY + oyStart));
        const int16_t yEnd = std::min<int16_t>(sprH, static_cast<int16_t>(dstY + oyEnd));
        if (yStart >= yEnd) {
            return;
        }

        auto to332 = [](uint16_t c) -> uint8_t {
            return static_cast<uint8_t>(((c & 0xE000u) >> 8) | ((c & 0x0700u) >> 6) | ((c & 0x0018u) >> 3));
        };

        const bool useCircle = circularMask && clipW > 0 && clipH > 0;
        const int32_t cx2 = static_cast<int32_t>(clipX) * 2 + clipW - 1;
        const int32_t cy2 = static_cast<int32_t>(clipY) * 2 + clipH - 1;
        const int32_t r2 = static_cast<int32_t>(std::min(clipW, clipH));
        const int32_t r2Sq = r2 * r2;

        for (int16_t y = yStart; y < yEnd; ++y) {
            int16_t rowOxStart = oxStart;
            int16_t rowOxEnd = oxEnd;
            if (useCircle) {
                const int32_t dy2 = static_cast<int32_t>(y) * 2 - cy2;
                const int32_t rem = r2Sq - dy2 * dy2;
                if (rem < 0) {
                    continue;
                }
                const int32_t hw2 = static_cast<int32_t>(std::sqrt(static_cast<float>(rem)));
                const int32_t rawMin = cx2 - hw2 + 1;
                const int32_t xMin = (rawMin <= 0) ? 0 : (rawMin / 2);
                const int32_t rawMax = cx2 + hw2;
                if (rawMax < 0) {
                    continue;
                }
                const int32_t xMaxExcl = rawMax / 2 + 1;
                rowOxStart = std::max<int16_t>(rowOxStart, static_cast<int16_t>(xMin - dstX));
                rowOxEnd = std::min<int16_t>(rowOxEnd, static_cast<int16_t>(xMaxExcl - dstX));
                if (rowOxStart >= rowOxEnd) {
                    continue;
                }
            }
            uint8_t* dstRow = ptr8 + static_cast<int32_t>(y) * sprW + dstX;
            for (int16_t ox = rowOxStart; ox < rowOxEnd; ++ox) {
                int32_t sx = (static_cast<int32_t>(ox) * srcCanvasW) / dstW - srcX0;
                if (sx < 0) {
                    sx = 0;
                } else if (sx >= srcWidth) {
                    sx = srcWidth - 1;
                }
                const uint8_t idx = pixels[sx];
                if (hasTrans && idx == transIdx) {
                    continue;
                }
                dstRow[ox] = to332(palette[idx]);
            }
        }
    }
    void drawSmoothArc(int16_t cx, int16_t cy, int16_t rOut, int16_t rIn,
                       uint32_t startAngle, uint32_t endAngle, uint16_t fg, uint16_t bg, bool roundEnds) {
        spr_.drawSmoothArc(cx, cy, rOut, rIn, startAngle, endAngle, fg, bg, roundEnds);
    }
    void drawCenteredText(const char* text, int16_t cx, int16_t cy,
                          uint8_t fontId, uint8_t size, uint16_t fg, uint16_t bg) {
        spr_.setTextDatum(MC_DATUM);
        spr_.setTextFont(fontId);
        spr_.setTextSize(size);
        spr_.setTextColor(fg, bg);
        spr_.drawString(text, cx, cy);
    }

private:
    TFT_eSprite& spr_;
};

#else

#include <Arduino_GFX_Library.h>

class DottieCanvas {
public:
    DottieCanvas() = default;
    void attach(Arduino_Canvas* gfx) { gfx_ = gfx; }

    int16_t width() const { return gfx_ ? gfx_->width() : 360; }
    int16_t height() const { return gfx_ ? gfx_->height() : 360; }

    void fillSprite(uint16_t color) {
        if (gfx_) gfx_->fillScreen(color);
    }
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
        if (gfx_) gfx_->fillRect(x, y, w, h, color);
    }
    void drawPixel(int16_t x, int16_t y, uint16_t color) {
        if (gfx_) gfx_->drawPixel(x, y, color);
    }
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
        if (gfx_) gfx_->drawLine(x0, y0, x1, y1, color);
    }
    void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color) {
        if (gfx_) gfx_->fillTriangle(x0, y0, x1, y1, x2, y2, color);
    }
    void fillSmoothCircle(int16_t x, int16_t y, int16_t r, uint16_t fg, uint16_t bg) {
        (void)bg;
        if (gfx_ && r > 0) gfx_->fillCircle(x, y, r, fg);
    }
    void fillSmoothRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t fg, uint16_t bg) {
        (void)bg;
        if (gfx_ && w > 0 && h > 0) gfx_->fillRoundRect(x, y, w, h, std::max<int16_t>(0, r), fg);
    }
    void drawWideLine(float x0, float y0, float x1, float y1, float stroke, uint16_t fg, uint16_t bg) {
        (void)bg;
        if (!gfx_) return;
        const float r = std::max(0.5f, stroke * 0.5f);
        const int16_t capR = static_cast<int16_t>(std::floor(r));
        const float dx = x1 - x0;
        const float dy = y1 - y0;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.5f) {
            gfx_->fillCircle(static_cast<int16_t>(std::lround(x0)), static_cast<int16_t>(std::lround(y0)),
                             std::max<int16_t>(1, capR), fg);
            return;
        }
        const float nx = (-dy / len) * r;
        const float ny = (dx / len) * r;
        const int16_t ax = static_cast<int16_t>(std::lround(x0 + nx));
        const int16_t ay = static_cast<int16_t>(std::lround(y0 + ny));
        const int16_t bx = static_cast<int16_t>(std::lround(x0 - nx));
        const int16_t by = static_cast<int16_t>(std::lround(y0 - ny));
        const int16_t cx = static_cast<int16_t>(std::lround(x1 + nx));
        const int16_t cy = static_cast<int16_t>(std::lround(y1 + ny));
        const int16_t dx2 = static_cast<int16_t>(std::lround(x1 - nx));
        const int16_t dy2 = static_cast<int16_t>(std::lround(y1 - ny));
        gfx_->fillTriangle(ax, ay, bx, by, cx, cy, fg);
        gfx_->fillTriangle(bx, by, dx2, dy2, cx, cy, fg);
        if (capR >= 1) {
            gfx_->fillCircle(static_cast<int16_t>(std::lround(x0)), static_cast<int16_t>(std::lround(y0)), capR, fg);
            gfx_->fillCircle(static_cast<int16_t>(std::lround(x1)), static_cast<int16_t>(std::lround(y1)), capR, fg);
        }
    }
    void drawSmoothArc(int16_t cx, int16_t cy, int16_t rOut, int16_t rIn,
                       uint32_t startAngle, uint32_t endAngle, uint16_t fg, uint16_t bg, bool roundEnds) {
        (void)bg;
        if (!gfx_ || rOut <= rIn) return;
        const uint32_t s = (startAngle + 90u) % 360u;
        const uint32_t e = (endAngle + 90u) % 360u;
        if (startAngle == 0u && endAngle == 360u) {
            gfx_->fillArc(cx, cy, rOut, rIn, 0.0f, 360.0f, fg);
            return;
        }
        if (s < e) {
            gfx_->fillArc(cx, cy, rOut, rIn, static_cast<float>(s), static_cast<float>(e), fg);
        } else if (s > e) {
            gfx_->fillArc(cx, cy, rOut, rIn, static_cast<float>(s), 360.0f, fg);
            if (e > 0u) {
                gfx_->fillArc(cx, cy, rOut, rIn, 0.0f, static_cast<float>(e), fg);
            }
        }
        if (roundEnds) {
            constexpr float kDegToRad = 0.017453292519943295f;
            const float midR = static_cast<float>(rIn + rOut) * 0.5f;
            const int16_t capR = std::max<int16_t>(1, (rOut - rIn) / 2);
            const float radS = static_cast<float>(startAngle) * kDegToRad;
            const float radE = static_cast<float>(endAngle) * kDegToRad;
            gfx_->fillCircle(cx - static_cast<int16_t>(std::lround(std::sin(radS) * midR)),
                             cy + static_cast<int16_t>(std::lround(std::cos(radS) * midR)), capR, fg);
            gfx_->fillCircle(cx - static_cast<int16_t>(std::lround(std::sin(radE) * midR)),
                             cy + static_cast<int16_t>(std::lround(std::cos(radE) * midR)), capR, fg);
        }
    }
    void drawCenteredText(const char* text, int16_t cx, int16_t cy,
                          uint8_t fontId, uint8_t size, uint16_t fg, uint16_t bg) {
        (void)bg;
        if (!gfx_ || text == nullptr) return;
        const uint8_t baseMul = (fontId >= 6) ? 3 : ((fontId >= 4) ? 2 : 1);
        const uint8_t ts = std::max<uint8_t>(1, static_cast<uint8_t>(baseMul * std::max<uint8_t>(1, size)));
        gfx_->setTextSize(ts);
        gfx_->setTextColor(fg);
        int16_t x1 = 0, y1 = 0;
        uint16_t w = 0, h = 0;
        gfx_->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
        gfx_->setCursor(cx - x1 - static_cast<int16_t>(w) / 2, cy - y1 - static_cast<int16_t>(h) / 2);
        gfx_->print(text);
    }
    void blitScaledRow(int16_t originX, int16_t dy, int16_t scale, const uint8_t* pixels, int16_t count,
                       const uint16_t* palette, bool hasTrans, uint8_t transIdx) {
        if (!gfx_ || pixels == nullptr || palette == nullptr || scale <= 0 || count <= 0) {
            return;
        }
        uint16_t* fb = gfx_->getFramebuffer();
        if (fb == nullptr) {
            return;
        }
        const int16_t sprW = gfx_->width();
        const int16_t sprH = gfx_->height();
        if (dy + scale <= 0 || dy >= sprH) {
            return;
        }
        const int16_t yStart = std::max<int16_t>(0, dy);
        const int16_t yEnd = std::min<int16_t>(sprH, dy + scale);
        if (scale == 3 && originX >= 0 && (originX + count * 3) <= sprW && (yEnd - yStart) == 3) {
            uint16_t* r0 = fb + yStart * sprW + originX;
            uint16_t* r1 = r0 + sprW;
            uint16_t* r2 = r1 + sprW;
            for (int16_t i = 0; i < count; ++i) {
                const uint8_t idx = pixels[i];
                if (hasTrans && idx == transIdx) {
                    r0 += 3;
                    r1 += 3;
                    r2 += 3;
                    continue;
                }
                const uint16_t c16 = palette[idx];
                r0[0] = c16; r0[1] = c16; r0[2] = c16; r0 += 3;
                r1[0] = c16; r1[1] = c16; r1[2] = c16; r1 += 3;
                r2[0] = c16; r2[1] = c16; r2[2] = c16; r2 += 3;
            }
            return;
        }
        for (int16_t i = 0; i < count; ++i) {
            const uint8_t idx = pixels[i];
            if (hasTrans && idx == transIdx) {
                continue;
            }
            const int16_t dx = originX + i * scale;
            const int16_t xStart = std::max<int16_t>(0, dx);
            const int16_t xEnd = std::min<int16_t>(sprW, dx + scale);
            if (xStart >= xEnd) {
                continue;
            }
            const uint16_t c16 = palette[idx];
            for (int16_t y = yStart; y < yEnd; ++y) {
                uint16_t* dst = fb + y * sprW + xStart;
                for (int16_t x = xStart; x < xEnd; ++x) {
                    *dst++ = c16;
                }
            }
        }
    }
    void blitRegionRow(int16_t dstX, int16_t dstY, int16_t dstW, int16_t dstH,
                       int16_t srcCanvasW, int16_t srcX0, int16_t srcWidth,
                       int16_t oyStart, int16_t oyEnd,
                       const uint8_t* pixels, const uint16_t* palette,
                       bool hasTrans, uint8_t transIdx,
                       bool circularMask, int16_t clipX, int16_t clipY, int16_t clipW, int16_t clipH) {
        if (!gfx_ || pixels == nullptr || palette == nullptr || dstW <= 0 || dstH <= 0 ||
            srcCanvasW <= 0 || srcWidth <= 0 || oyStart >= oyEnd) {
            return;
        }
        uint16_t* fb = gfx_->getFramebuffer();
        if (fb == nullptr) {
            return;
        }
        const int16_t sprW = gfx_->width();
        const int16_t sprH = gfx_->height();

        int16_t oxStart = static_cast<int16_t>((static_cast<int32_t>(srcX0) * dstW + srcCanvasW - 1) / srcCanvasW);
        int16_t oxEnd = static_cast<int16_t>((static_cast<int32_t>(srcX0 + srcWidth) * dstW + srcCanvasW - 1) / srcCanvasW);
        oxStart = std::max<int16_t>(0, std::min<int16_t>(dstW, oxStart));
        oxEnd = std::max<int16_t>(0, std::min<int16_t>(dstW, oxEnd));
        if (dstX + oxStart < 0) {
            oxStart = static_cast<int16_t>(-dstX);
        }
        if (dstX + oxEnd > sprW) {
            oxEnd = static_cast<int16_t>(sprW - dstX);
        }
        if (oxStart >= oxEnd) {
            return;
        }

        const int16_t yStart = std::max<int16_t>(0, static_cast<int16_t>(dstY + oyStart));
        const int16_t yEnd = std::min<int16_t>(sprH, static_cast<int16_t>(dstY + oyEnd));
        if (yStart >= yEnd) {
            return;
        }

        const bool useCircle = circularMask && clipW > 0 && clipH > 0;
        const int32_t cx2 = static_cast<int32_t>(clipX) * 2 + clipW - 1;
        const int32_t cy2 = static_cast<int32_t>(clipY) * 2 + clipH - 1;
        const int32_t r2 = static_cast<int32_t>(std::min(clipW, clipH));
        const int32_t r2Sq = r2 * r2;

        for (int16_t y = yStart; y < yEnd; ++y) {
            int16_t rowOxStart = oxStart;
            int16_t rowOxEnd = oxEnd;
            if (useCircle) {
                const int32_t dy2 = static_cast<int32_t>(y) * 2 - cy2;
                const int32_t rem = r2Sq - dy2 * dy2;
                if (rem < 0) {
                    continue;
                }
                const int32_t hw2 = static_cast<int32_t>(std::sqrt(static_cast<float>(rem)));
                const int32_t rawMin = cx2 - hw2 + 1;
                const int32_t xMin = (rawMin <= 0) ? 0 : (rawMin / 2);
                const int32_t rawMax = cx2 + hw2;
                if (rawMax < 0) {
                    continue;
                }
                const int32_t xMaxExcl = rawMax / 2 + 1;
                rowOxStart = std::max<int16_t>(rowOxStart, static_cast<int16_t>(xMin - dstX));
                rowOxEnd = std::min<int16_t>(rowOxEnd, static_cast<int16_t>(xMaxExcl - dstX));
                if (rowOxStart >= rowOxEnd) {
                    continue;
                }
            }
            uint16_t* dstRow = fb + static_cast<int32_t>(y) * sprW + dstX;
            for (int16_t ox = rowOxStart; ox < rowOxEnd; ++ox) {
                int32_t sx = (static_cast<int32_t>(ox) * srcCanvasW) / dstW - srcX0;
                if (sx < 0) {
                    sx = 0;
                } else if (sx >= srcWidth) {
                    sx = srcWidth - 1;
                }
                const uint8_t idx = pixels[sx];
                if (hasTrans && idx == transIdx) {
                    continue;
                }
                dstRow[ox] = palette[idx];
            }
        }
    }

private:
    Arduino_Canvas* gfx_ = nullptr;
};

#endif

#else

#include <cstdint>
#include <string>
#include <vector>

static inline uint32_t millis() { return 0u; }

class DottieCanvas {
public:
    DottieCanvas() = default;
    explicit DottieCanvas(int16_t w, int16_t h) : width_(w), height_(h) {}

    void setSize(int16_t w, int16_t h) { width_ = w; height_ = h; }
    int16_t width() const { return width_; }
    int16_t height() const { return height_; }

    void resetStats() {
        fillSpriteCount = 0;
        fillRectCount = 0;
        drawPixelCount = 0;
        drawLineCount = 0;
        fillTriangleCount = 0;
        smoothCircleCount = 0;
        smoothRectCount = 0;
        wideLineCount = 0;
        drawSmoothArcCount = 0;
        textCount = 0;
        blitRowCount = 0;
        blitRegionRowCount = 0;
        drawnTexts.clear();
    }

    void fillSprite(uint16_t) { ++fillSpriteCount; }
    void fillRect(int16_t, int16_t, int16_t, int16_t, uint16_t) { ++fillRectCount; }
    void drawPixel(int16_t, int16_t, uint16_t) { ++drawPixelCount; }
    void drawLine(int16_t, int16_t, int16_t, int16_t, uint16_t) { ++drawLineCount; }
    void fillTriangle(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, uint16_t) { ++fillTriangleCount; }
    void fillSmoothCircle(int16_t, int16_t, int16_t, uint16_t, uint16_t) { ++smoothCircleCount; }
    void fillSmoothRoundRect(int16_t, int16_t, int16_t, int16_t, int16_t, uint16_t, uint16_t) { ++smoothRectCount; }
    void drawWideLine(float, float, float, float, float, uint16_t, uint16_t) { ++wideLineCount; }
    void drawSmoothArc(int16_t, int16_t, int16_t, int16_t, uint32_t, uint32_t, uint16_t, uint16_t, bool) {
        ++drawSmoothArcCount;
    }
    void drawCenteredText(const char* text, int16_t, int16_t, uint8_t, uint8_t, uint16_t, uint16_t) {
        ++textCount;
        if (text != nullptr) drawnTexts.emplace_back(text);
    }
    void blitScaledRow(int16_t, int16_t, int16_t, const uint8_t*, int16_t, const uint16_t*, bool, uint8_t) {
        ++blitRowCount;
    }
    void blitRegionRow(int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t,
                       const uint8_t*, const uint16_t*, bool, uint8_t, bool, int16_t, int16_t, int16_t, int16_t) {
        ++blitRowCount;
        ++blitRegionRowCount;
    }

    uint32_t fillSpriteCount = 0;
    uint32_t fillRectCount = 0;
    uint32_t drawPixelCount = 0;
    uint32_t drawLineCount = 0;
    uint32_t fillTriangleCount = 0;
    uint32_t smoothCircleCount = 0;
    uint32_t smoothRectCount = 0;
    uint32_t wideLineCount = 0;
    uint32_t drawSmoothArcCount = 0;
    uint32_t textCount = 0;
    uint32_t blitRowCount = 0;
    uint32_t blitRegionRowCount = 0;
    std::vector<std::string> drawnTexts;

private:
    int16_t width_ = 240;
    int16_t height_ = 240;
};

#endif
