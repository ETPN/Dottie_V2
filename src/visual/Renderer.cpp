#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "GifPlayer.h"
#include "GifSlot.h"
#include "PidCatalog.h"
#include "PixelIcons.h"

namespace {

constexpr float kDegToRad = 0.017453292519943295f;
constexpr float kTwoPi = 6.283185307179586f;

struct ThemePalette {
    uint16_t bg;
    uint16_t track;
    uint16_t accent;
    uint16_t eye;
    uint16_t warn;
    uint16_t alert;
    uint16_t blush;
    uint16_t text;
    uint16_t muted;
    uint16_t pillBg;
};

int16_t sc(float px, float scale) {
    return static_cast<int16_t>(std::lround(px * scale));
}

int16_t scMin1(float px, float scale) {
    return std::max<int16_t>(1, sc(px, scale));
}

float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

uint16_t dimColor565(uint16_t color, float factor) {
    const uint8_t r = static_cast<uint8_t>(((color >> 11) & 0x1Fu) * factor);
    const uint8_t g = static_cast<uint8_t>(((color >> 5) & 0x3Fu) * factor);
    const uint8_t b = static_cast<uint8_t>((color & 0x1Fu) * factor);
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

uint16_t rgb888To565(uint32_t rgb) {
    const uint8_t r = static_cast<uint8_t>((rgb >> 16) & 0xFFu);
    const uint8_t g = static_cast<uint8_t>((rgb >> 8) & 0xFFu);
    const uint8_t b = static_cast<uint8_t>(rgb & 0xFFu);
    return static_cast<uint16_t>(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

ThemePalette paletteFor(const DottieConfig& cfg, bool isNight) {
    ThemePalette pal{};
    pal.bg = 0x0000;
    pal.track = isNight ? 0x2108 : 0x4208;
    pal.warn = 0xFFE0;
    pal.alert = 0xF800;
    pal.blush = 0xFA9A;
    pal.text = isNight ? 0xCE79 : 0xFFFF;
    pal.muted = isNight ? 0x528A : 0x8410;
    pal.pillBg = isNight ? 0x2108 : 0x4208;

    switch (cfg.theme) {
        case ThemeId::JdmRed:
            pal.accent = 0xF800;
            pal.eye = 0xFBE0;
            break;
        case ThemeId::SakuraPink:
            pal.accent = 0xFC9F;
            pal.eye = 0xFFDF;
            break;
        case ThemeId::MatrixGreen:
            pal.accent = 0x07E0;
            pal.eye = 0x07E0;
            break;
        case ThemeId::Amber:
            pal.accent = 0xFC00;
            pal.eye = 0xFFE0;
            break;
        case ThemeId::Custom:
            pal.accent = rgb888To565(cfg.customAccentRgb);
            pal.eye = rgb888To565(cfg.customEyeRgb);
            break;
        case ThemeId::CyberCyan:
        default:
            pal.accent = 0x07FF;
            pal.eye = 0x07FF;
            break;
    }

    if (isNight) {
        pal.accent = dimColor565(pal.accent, 0.72f);
        pal.eye = dimColor565(pal.eye, 0.78f);
        pal.blush = dimColor565(pal.blush, 0.65f);
    }
    return pal;
}

constexpr uint16_t kSinQ15[91] = {
    0,     572,   1144,  1715,  2286,  2856,  3425,  3993,  4560,  5126,
    5690,  6252,  6813,  7371,  7927,  8481,  9032,  9580,  10126, 10668,
    11207, 11743, 12275, 12803, 13328, 13848, 14364, 14876, 15383, 15886,
    16384, 16876, 17364, 17846, 18323, 18794, 19260, 19720, 20173, 20621,
    21062, 21497, 21925, 22347, 22762, 23170, 23571, 23964, 24351, 24730,
    25101, 25465, 25821, 26169, 26509, 26841, 27165, 27481, 27788, 28087,
    28377, 28659, 28932, 29196, 29451, 29697, 29934, 30162, 30381, 30591,
    30791, 30982, 31163, 31335, 31498, 31650, 31794, 31927, 32051, 32165,
    32269, 32364, 32448, 32523, 32587, 32642, 32687, 32722, 32747, 32762,
    32767
};

float fastSinDeg(float deg) {
    float a = std::fmod(deg, 360.0f);
    if (a < 0.0f) a += 360.0f;
    float sign = 1.0f;
    if (a >= 180.0f) {
        a -= 180.0f;
        sign = -1.0f;
    }
    if (a > 90.0f) {
        a = 180.0f - a;
    }
    const int idx = static_cast<int>(a);
    const float frac = a - static_cast<float>(idx);
    const float s0 = static_cast<float>(kSinQ15[idx]);
    const float s1 = (idx < 90) ? static_cast<float>(kSinQ15[idx + 1]) : s0;
    return sign * (s0 + (s1 - s0) * frac) * (1.0f / 32767.0f);
}

float fastCosDeg(float deg) {
    return fastSinDeg(deg + 90.0f);
}

void drawFastArc(DottieCanvas& spr, int16_t cx, int16_t cy, int16_t rOut, int16_t rIn,
                 float startDeg, float sweepDeg, uint16_t fg, uint16_t bg, bool roundEnds) {
    if (sweepDeg <= 0.1f || rOut <= rIn) {
        return;
    }
    if (sweepDeg > 360.0f) {
        sweepDeg = 360.0f;
    }
    const float stepDeg = (sweepDeg >= 359.5f) ? 10.0f : 8.0f;
    const int steps = std::max(1, static_cast<int>(std::ceil(sweepDeg / stepDeg)));
    const float dDeg = sweepDeg / static_cast<float>(steps);
    const float fOut = static_cast<float>(rOut);
    const float fIn = static_cast<float>(rIn);

    auto ptX = [cx](float deg, float rad) -> int16_t {
        return static_cast<int16_t>(std::lround(static_cast<float>(cx) - fastSinDeg(deg) * rad));
    };
    auto ptY = [cy](float deg, float rad) -> int16_t {
        return static_cast<int16_t>(std::lround(static_cast<float>(cy) + fastCosDeg(deg) * rad));
    };

    int16_t prevOx = ptX(startDeg, fOut);
    int16_t prevOy = ptY(startDeg, fOut);
    int16_t prevIx = ptX(startDeg, fIn);
    int16_t prevIy = ptY(startDeg, fIn);

    for (int i = 1; i <= steps; ++i) {
        const float deg = startDeg + dDeg * static_cast<float>(i);
        const int16_t ox = ptX(deg, fOut);
        const int16_t oy = ptY(deg, fOut);
        const int16_t ix = ptX(deg, fIn);
        const int16_t iy = ptY(deg, fIn);
        spr.fillTriangle(prevOx, prevOy, ox, oy, ix, iy, fg);
        spr.fillTriangle(prevOx, prevOy, ix, iy, prevIx, prevIy, fg);
        prevOx = ox;
        prevOy = oy;
        prevIx = ix;
        prevIy = iy;
    }

    if (roundEnds && sweepDeg < 359.5f) {
        const float rMid = 0.5f * (fOut + fIn);
        const int16_t capR = std::max<int16_t>(1, (rOut - rIn) / 2);
        spr.fillSmoothCircle(ptX(startDeg, rMid), ptY(startDeg, rMid), capR, fg, bg);
        spr.fillSmoothCircle(ptX(startDeg + sweepDeg, rMid), ptY(startDeg + sweepDeg, rMid), capR, fg, bg);
    }
}

void drawFullRingTrack(DottieCanvas& spr, int16_t cx, int16_t cy, int16_t rOut, int16_t rIn,
                       uint16_t fg, uint16_t bg) {
    drawFastArc(spr, cx, cy, rOut, rIn, 0.0f, 360.0f, fg, bg, false);
}

void drawEye(DottieCanvas& spr, int16_t ex, int16_t ey, int16_t ew, int16_t eh, int16_t radius,
             float lidTop, float lidBottom, float lidTilt, bool isLeft, uint16_t eyeColor,
             uint16_t bgColor, float scale) {
    const int16_t left = ex - ew / 2;
    const int16_t top = ey - eh / 2;

    if (lidTop >= 0.85f) {
        // Closed blink arc/line
        const int16_t blinkY = ey + sc(2.0f, scale);
        const int16_t stroke = scMin1(4.0f, scale);
        spr.drawWideLine(static_cast<float>(left + sc(2.0f, scale)), static_cast<float>(blinkY),
                         static_cast<float>(left + ew - sc(2.0f, scale)), static_cast<float>(blinkY),
                         static_cast<float>(stroke), eyeColor, bgColor);
        return;
    }

    const int16_t safeRadius = std::min<int16_t>(radius, std::min(ew, eh) / 2);
    spr.fillSmoothRoundRect(left, top, ew, eh, safeRadius, eyeColor, bgColor);

    // Specular highlight when eye is reasonably open
    if (lidTop < 0.55f) {
        const int16_t specR = scMin1(3.5f, scale);
        const int16_t specX = left + ew / 3;
        const int16_t specY = top + eh / 4;
        spr.fillSmoothCircle(specX, specY, specR, 0xFFFF, eyeColor);
    }

    // Top eyelid cutout
    if (lidTop > 0.02f) {
        const int16_t coverH = static_cast<int16_t>(std::lround(clampf(lidTop, 0.0f, 1.0f) * eh));
        spr.fillRect(left - 1, top - 1, ew + 2, coverH + 1, bgColor);
    }

    // Angled brow/lid tilt cutout (+tilt slopes down toward inner nose bridge)
    if (std::fabs(lidTilt) > 0.03f) {
        const float tiltPx = clampf(lidTilt, -0.6f, 0.6f) * static_cast<float>(eh) * 0.45f;
        const int16_t lidBaseY = top + static_cast<int16_t>(std::lround(clampf(lidTop, 0.0f, 0.8f) * eh));
        const int16_t innerX = isLeft ? (left + ew + 1) : (left - 1);
        const int16_t outerX = isLeft ? (left - 1) : (left + ew + 1);
        const int16_t drop = static_cast<int16_t>(std::lround(std::fabs(tiltPx)));
        if (tiltPx > 0.0f) {
            spr.fillTriangle(outerX, lidBaseY - 1, innerX, lidBaseY - 1, innerX, lidBaseY + drop, bgColor);
        } else {
            spr.fillTriangle(outerX, lidBaseY - 1, innerX, lidBaseY - 1, outerX, lidBaseY + drop, bgColor);
        }
    }

    // Bottom cheek push-up cutout for happy ^_^ squint
    if (lidBottom > 0.04f) {
        const int16_t pushH = static_cast<int16_t>(std::lround(clampf(lidBottom, 0.0f, 0.5f) * eh));
        const int16_t maskY = top + eh - pushH;
        spr.fillSmoothRoundRect(left - 1, maskY, ew + 2, pushH + safeRadius + 2, safeRadius, bgColor, bgColor);
    }
}

void drawDanceEqualizer(DottieCanvas& spr, int16_t cx, int16_t cy, float scale,
                        float intensity, uint32_t nowMs, uint16_t color, uint16_t bgColor) {
    constexpr int kBars = 5;
    static constexpr float kWeights[kBars] = {0.55f, 0.85f, 1.0f, 0.85f, 0.55f};
    const int16_t bw = scMin1(5.0f, scale);
    const int16_t gap = scMin1(4.5f, scale);
    const int16_t totalW = kBars * bw + (kBars - 1) * gap;
    const int16_t startX = cx - totalW / 2;
    const float energy = 0.45f + 0.55f * clampf(intensity, 0.0f, 1.0f);
    const float tSec = static_cast<float>(nowMs % 571u) / 571.0f * kTwoPi;
    for (int i = 0; i < kBars; ++i) {
        const float wave = 0.25f + 0.75f * std::fabs(std::sin(tSec + static_cast<float>(i) * 1.15f));
        const int16_t bh = scMin1((5.0f + wave * 17.0f * kWeights[i]) * energy, scale);
        const int16_t bx = startX + i * (bw + gap);
        spr.fillSmoothRoundRect(bx, cy - bh / 2, bw, bh, std::max<int16_t>(1, bw / 2), color, bgColor);
    }
}

void drawDanceRaveWave(DottieCanvas& spr, int16_t cx, int16_t cy, float scale,
                       float intensity, uint32_t nowMs, uint16_t accCol, uint16_t warnCol, uint16_t bgColor) {
    constexpr int kBars = 7;
    const int16_t bw = scMin1(4.0f, scale);
    const int16_t gap = scMin1(3.5f, scale);
    const int16_t totalW = kBars * bw + (kBars - 1) * gap;
    const int16_t startX = cx - totalW / 2;
    const float energy = 0.55f + 0.45f * clampf(intensity, 0.0f, 1.0f);
    const float tSec = static_cast<float>(nowMs % 393u) / 393.0f * kTwoPi;
    for (int i = 0; i < kBars; ++i) {
        const float wave = std::fabs(std::sin(tSec + static_cast<float>(i) * 0.9f));
        const int16_t bh = scMin1((5.0f + wave * 18.0f) * energy, scale);
        const int16_t bx = startX + i * (bw + gap);
        const uint16_t c = ((i + static_cast<int>(nowMs / 140u)) & 1) ? accCol : warnCol;
        spr.fillSmoothRoundRect(bx, cy - bh / 2, bw, bh, std::max<int16_t>(1, bw / 2), c, bgColor);
    }
}

void drawBracingFrown(DottieCanvas& spr, int16_t mx, int16_t my, float scale, uint32_t nowMs,
                      uint16_t col, uint16_t bgCol) {
    const float stroke = static_cast<float>(scMin1(2.5f, scale));
    const int16_t hw = scMin1(14.0f, scale);
    const int16_t mw = scMin1(5.0f, scale);
    const int16_t rise = scMin1(6.0f, scale);
    const int16_t pulseY = sc(std::sin(static_cast<float>(nowMs % 240u) / 240.0f * kTwoPi) * 1.2f, scale);
    spr.drawWideLine(mx - hw, my + rise + pulseY, mx - mw, my - rise / 2 + pulseY,
                     stroke * 1.15f, col, bgCol);
    spr.drawWideLine(mx - mw, my - rise / 2 + pulseY, mx + mw, my - rise / 2 + pulseY,
                     stroke * 1.15f, col, bgCol);
    spr.drawWideLine(mx + mw, my - rise / 2 + pulseY, mx + hw, my + rise + pulseY,
                     stroke * 1.15f, col, bgCol);
}

void drawScaredMouth(DottieCanvas& spr, int16_t mx, int16_t my, float scale,
                     uint16_t col, uint16_t bgCol) {
    const float stroke = static_cast<float>(scMin1(2.5f, scale));
    const int16_t mw = scMin1(22.0f, scale);
    const int16_t mh = scMin1(16.0f, scale);
    const int16_t rad = scMin1(8.0f, scale);
    const int16_t mTop = my - sc(6.0f, scale);
    const int16_t padM = scMin1(3.0f, scale);
    const int16_t lipY = my + sc(5.0f, scale);
    spr.fillSmoothRoundRect(mx - mw / 2, mTop, mw, mh, rad, col, bgCol);
    spr.fillSmoothRoundRect(mx - mw / 2 + padM, mTop + padM, mw - padM * 2, mh - padM * 2,
                            std::max<int16_t>(1, rad - padM), bgCol, col);
    spr.fillRect(mx - mw / 2 - 1, lipY, mw + 2, std::max<int16_t>(1, (mTop + mh) - lipY + 2), bgCol);
    spr.drawWideLine(mx - mw / 2 + sc(1.0f, scale), lipY + sc(1.0f, scale),
                     mx, lipY - sc(2.0f, scale), stroke, col, bgCol);
    spr.drawWideLine(mx, lipY - sc(2.0f, scale),
                     mx + mw / 2 - sc(1.0f, scale), lipY + sc(1.0f, scale), stroke, col, bgCol);
}

void drawMouth(DottieCanvas& spr, int16_t mx, int16_t my, float scale, const PersonalityOutput& p,
               const ThemePalette& pal, uint32_t nowMs) {
    const float stroke = static_cast<float>(scMin1(2.5f, scale));
    const uint16_t col = (p.state == ReactionState::HardBrake || p.state == ReactionState::Scared)
                             ? pal.alert
                             : ((p.state == ReactionState::Surprised || p.state == ReactionState::ChimeDriving)
                                    ? pal.warn
                                    : pal.eye);

    switch (p.state) {
        case ReactionState::Scared: {
            drawScaredMouth(spr, mx, my + sc(2.0f, scale), scale, col, pal.bg);
            break;
        }
        case ReactionState::Surprised: {
            // Surprised open 'O' mouth
            const int16_t mr = scMin1(8.5f, scale);
            spr.fillSmoothCircle(mx, my + sc(2.0f, scale), mr, col, pal.bg);
            spr.fillSmoothCircle(mx, my + sc(2.0f, scale), std::max<int16_t>(1, mr - scMin1(2.5f, scale)),
                                 pal.bg, col);
            break;
        }
        case ReactionState::HardBrake: {
            // Bold downturned bracing frown (/‾\)
            drawBracingFrown(spr, mx, my + sc(2.0f, scale), scale, nowMs, col, pal.bg);
            break;
        }
        case ReactionState::Dancing:
            if (p.danceVariant == 1u) {
                // Dance 2: Excited open smile 'D'
                const int16_t mw = scMin1(22.0f, scale);
                const int16_t mh = scMin1(11.0f + 4.0f * p.pose.hudIntensity, scale);
                spr.fillSmoothRoundRect(mx - mw / 2, my - sc(2.0f, scale), mw, mh, mh / 2, col, pal.bg);
                spr.fillRect(mx - mw / 2 - 1, my - sc(4.0f, scale), mw + 2, mh / 2, pal.bg);
            } else if (p.danceVariant == 2u) {
                // Dance 3: High-energy 7-bar rave wave
                drawDanceRaveWave(spr, mx, my + sc(2.0f, scale), scale, p.pose.hudIntensity, nowMs, pal.accent, pal.warn, pal.bg);
            } else {
                // Dance 1: 5-bar symmetric equalizer
                drawDanceEqualizer(spr, mx, my + sc(2.0f, scale), scale, p.pose.hudIntensity, nowMs, pal.accent, pal.bg);
            }
            break;
        case ReactionState::HardAccel: {
            // Excited open smile 'D'
            const int16_t mw = scMin1(22.0f, scale);
            const int16_t mh = scMin1(10.0f + 4.0f * p.pose.hudIntensity, scale);
            spr.fillSmoothRoundRect(mx - mw / 2, my - sc(2.0f, scale), mw, mh, mh / 2, col, pal.bg);
            spr.fillRect(mx - mw / 2 - 1, my - sc(4.0f, scale), mw + 2, mh / 2, pal.bg);
            break;
        }
        case ReactionState::ChimeParked: {
            const int16_t mr = scMin1(4.5f, scale);
            spr.fillSmoothCircle(mx, my + sc(2.0f, scale), mr, pal.accent, pal.bg);
            spr.fillSmoothCircle(mx, my + sc(2.0f, scale), std::max<int16_t>(1, mr - scMin1(2.0f, scale)),
                                 pal.bg, pal.accent);
            break;
        }
        case ReactionState::ChimeDriving: {
            // Concerned frown curve ("check dash!")
            const int16_t hw = scMin1(10.0f, scale);
            const int16_t dip = scMin1(4.0f, scale);
            spr.drawWideLine(mx - hw, my + dip, mx, my - dip / 2, stroke, pal.warn, pal.bg);
            spr.drawWideLine(mx, my - dip / 2, mx + hw, my + dip, stroke, pal.warn, pal.bg);
            break;
        }
        case ReactionState::Sleepy: {
            // Tiny peaceful 'o' / '-'
            const int16_t mr = scMin1(3.5f, scale);
            spr.fillSmoothCircle(mx, my + sc(2.0f, scale), mr, col, pal.bg);
            break;
        }
        case ReactionState::HardCornerLeft:
        case ReactionState::HardCornerRight: {
            // Sharp G-force cornering grimace angled toward the turn
            const float dx = (p.state == ReactionState::HardCornerLeft) ? -1.0f : 1.0f;
            spr.drawWideLine(mx - sc(12.0f, scale), my + sc(2.5f * dx, scale),
                             mx, my + sc(1.5f, scale), stroke, col, pal.bg);
            spr.drawWideLine(mx, my + sc(1.5f, scale),
                             mx + sc(12.0f, scale), my - sc(3.5f * dx, scale), stroke, col, pal.bg);
            break;
        }
        case ReactionState::HighSpeed: {
            // Confident smirk
            spr.drawWideLine(mx - sc(9.0f, scale), my + sc(2.0f, scale),
                             mx + sc(9.0f, scale), my - sc(3.0f, scale),
                             stroke, col, pal.bg);
            break;
        }
        case ReactionState::Idle:
        default: {
            // Cute cat-mouth 'w' or gentle smile
            const int16_t hw = scMin1(8.0f, scale);
            const int16_t dip = scMin1(4.0f, scale);
            spr.drawWideLine(mx - hw, my, mx - hw / 2, my + dip, stroke, col, pal.bg);
            spr.drawWideLine(mx - hw / 2, my + dip, mx, my, stroke, col, pal.bg);
            spr.drawWideLine(mx, my, mx + hw / 2, my + dip, stroke, col, pal.bg);
            spr.drawWideLine(mx + hw / 2, my + dip, mx + hw, my, stroke, col, pal.bg);
            break;
        }
    }
}

void drawFaceIcons(DottieCanvas& spr, int16_t faceCx, int16_t faceCy, float faceScale,
                   const PersonalityOutput& p, const ThemePalette& pal, uint32_t nowMs) {
    const uint8_t iconScale = std::max<uint8_t>(1, static_cast<uint8_t>(std::lround(faceScale)));
    const int16_t iconBob = static_cast<int16_t>(std::lround(std::sin(static_cast<float>(nowMs % 1200u) / 1200.0f * kTwoPi) * 3.0f * faceScale));

    if (p.state == ReactionState::Dancing) {
        PixelIcons::drawIcon1Bit(spr, faceCx + sc(52.0f, faceScale), faceCy - sc(54.0f, faceScale) + iconBob,
                                 PixelIcons::kIconMusicNote, PixelIcons::kIconWidth, PixelIcons::kIconHeight,
                                 pal.accent, iconScale);
        if (p.danceVariant >= 1u) {
            PixelIcons::drawIcon1Bit(spr, faceCx - sc(68.0f, faceScale), faceCy - sc(54.0f, faceScale) - iconBob,
                                     PixelIcons::kIconMusicNote, PixelIcons::kIconWidth, PixelIcons::kIconHeight,
                                     p.danceVariant == 2u ? pal.warn : pal.accent, iconScale);
        }
    } else if (p.state == ReactionState::HardAccel || p.state == ReactionState::HighSpeed) {
        PixelIcons::drawIcon1Bit(spr, faceCx + sc(52.0f, faceScale), faceCy - sc(54.0f, faceScale) + iconBob,
                                 PixelIcons::kIconFlame, PixelIcons::kIconWidth, PixelIcons::kIconHeight,
                                 pal.warn, iconScale);
    } else if (p.state == ReactionState::Sleepy) {
        PixelIcons::drawIcon1Bit(spr, faceCx + sc(48.0f, faceScale), faceCy - sc(56.0f, faceScale) - std::abs(iconBob),
                                 PixelIcons::kIconZzz, PixelIcons::kIconWidth, PixelIcons::kIconHeight,
                                 pal.muted, iconScale);
    } else if (p.state == ReactionState::Scared) {
        const int16_t rapidBob = static_cast<int16_t>(std::lround(std::sin(static_cast<float>(nowMs % 300u) / 300.0f * kTwoPi) * 3.0f * faceScale));
        PixelIcons::drawIcon1Bit(spr, faceCx + sc(54.0f, faceScale), faceCy - sc(48.0f, faceScale) + rapidBob,
                                 PixelIcons::kIconSweatDrop, PixelIcons::kIconWidth, PixelIcons::kIconHeight,
                                 pal.accent, iconScale);
        // Vertical anime dread lines across top forehead
        const float dreadStroke = static_cast<float>(scMin1(1.6f, faceScale));
        for (int i = -1; i <= 1; ++i) {
            const int16_t dx = faceCx + sc(static_cast<float>(i) * 14.0f, faceScale);
            const int16_t dy = faceCy - sc(54.0f, faceScale);
            spr.drawWideLine(dx, dy, dx, dy + scMin1(12.0f, faceScale), dreadStroke, pal.muted, pal.bg);
        }
    } else if (p.state == ReactionState::Surprised || p.state == ReactionState::ChimeDriving) {
        // Bold '!' exclamation mark beside head
        const int16_t ex = faceCx + sc(62.0f, faceScale);
        const int16_t ey = faceCy - sc(46.0f, faceScale);
        const float exStroke = static_cast<float>(scMin1(3.2f, faceScale));
        spr.drawWideLine(ex, ey, ex, ey + scMin1(14.0f, faceScale), exStroke, pal.warn, pal.bg);
        spr.fillSmoothCircle(ex, ey + scMin1(21.0f, faceScale), scMin1(2.5f, faceScale), pal.warn, pal.bg);
    } else if (p.state == ReactionState::ChimeParked) {
        // Pulsing curved sound-wave arcs beside head
        const int16_t wx = faceCx + sc(56.0f, faceScale);
        const int16_t wy = faceCy - sc(36.0f, faceScale);
        const uint32_t pulse = (nowMs / 240u) % 2u;
        drawFastArc(spr, wx, wy, scMin1(10.0f, faceScale), scMin1(8.0f, faceScale),
                    220.0f, 100.0f, pal.accent, pal.bg, true);
        if (pulse) {
            drawFastArc(spr, wx, wy, scMin1(16.0f, faceScale), scMin1(14.0f, faceScale),
                        220.0f, 100.0f, pal.accent, pal.bg, true);
        }
    } else if (p.state == ReactionState::HardBrake ||
               p.state == ReactionState::HardCornerLeft ||
               p.state == ReactionState::HardCornerRight) {
        PixelIcons::drawIcon1Bit(spr, faceCx + sc(54.0f, faceScale), faceCy - sc(46.0f, faceScale),
                                 PixelIcons::kIconSweatDrop, PixelIcons::kIconWidth, PixelIcons::kIconHeight,
                                 pal.accent, iconScale);
    }
}

void drawFourPointStar(DottieCanvas& spr, int16_t cx, int16_t cy, int16_t rOuter, int16_t rInner, uint16_t color) {
    spr.fillTriangle(cx, cy - rOuter, cx + rInner, cy - rInner, cx - rInner, cy - rInner, color);
    spr.fillTriangle(cx, cy + rOuter, cx - rInner, cy + rInner, cx + rInner, cy + rInner, color);
    spr.fillTriangle(cx - rOuter, cy, cx - rInner, cy - rInner, cx - rInner, cy + rInner, color);
    spr.fillTriangle(cx + rOuter, cy, cx + rInner, cy + rInner, cx + rInner, cy - rInner, color);
    spr.fillRect(cx - rInner, cy - rInner, rInner * 2 + 1, rInner * 2 + 1, color);
}

void drawAnimeBrow(DottieCanvas& spr, int16_t ex, int16_t browY, float dir, float tilt, float scale,
                   uint16_t col, uint16_t bgCol) {
    const float stroke = static_cast<float>(scMin1(2.2f, scale));
    const int16_t innerX = ex - static_cast<int16_t>(std::lround(dir * 16.0f * scale));
    const int16_t midX = ex + static_cast<int16_t>(std::lround(dir * 2.0f * scale));
    const int16_t outerX = ex + static_cast<int16_t>(std::lround(dir * 20.0f * scale));
    const int16_t tiltPx = sc(clampf(tilt, -0.5f, 0.5f) * 8.0f, scale);

    const int16_t y0 = browY + tiltPx;
    const int16_t y1 = browY - scMin1(3.5f, scale);
    const int16_t y2 = browY + sc(2.0f, scale) - tiltPx / 2;
    spr.drawWideLine(innerX, y0, midX, y1, stroke, col, bgCol);
    spr.drawWideLine(midX, y1, outerX, y2, stroke * 0.85f, col, bgCol);
}

void drawAnimeHappyEye(DottieCanvas& spr, int16_t ex, int16_t ey, float dir, float scale,
                       uint16_t lashCol, uint16_t creaseCol, uint16_t bgCol) {
    // Upward curved happy crescent (^), thick upper lash, winged outer lashes, double-lid crease
    const float thick = static_cast<float>(scMin1(4.2f, scale));
    const float thin = static_cast<float>(scMin1(1.3f, scale));

    const int16_t p0x = ex - static_cast<int16_t>(std::lround(dir * 16.0f * scale));
    const int16_t p1x = ex - static_cast<int16_t>(std::lround(dir * 6.0f * scale));
    const int16_t p2x = ex + static_cast<int16_t>(std::lround(dir * 7.0f * scale));
    const int16_t p3x = ex + static_cast<int16_t>(std::lround(dir * 18.0f * scale));

    const int16_t p0y = ey + sc(5.0f, scale);
    const int16_t p1y = ey - sc(4.0f, scale);
    const int16_t p2y = ey - sc(4.0f, scale);
    const int16_t p3y = ey + sc(6.0f, scale);

    spr.drawWideLine(p0x, p0y, p1x, p1y, thick * 0.85f, lashCol, bgCol);
    spr.drawWideLine(p1x, p1y, p2x, p2y, thick, lashCol, bgCol);
    spr.drawWideLine(p2x, p2y, p3x, p3y, thick * 0.9f, lashCol, bgCol);

    // Winged outer lash flicks
    spr.drawWideLine(p3x - static_cast<int16_t>(std::lround(dir * 3.0f * scale)), p3y - sc(2.0f, scale),
                     p3x + static_cast<int16_t>(std::lround(dir * 7.0f * scale)), p3y - sc(1.0f, scale),
                     thin * 1.4f, lashCol, bgCol);
    spr.drawWideLine(p2x + static_cast<int16_t>(std::lround(dir * 5.0f * scale)), p2y + sc(3.0f, scale),
                     p3x + static_cast<int16_t>(std::lround(dir * 5.0f * scale)), p2y - sc(2.0f, scale),
                     thin * 1.2f, lashCol, bgCol);

    // Thin double-eyelid crease arc + inner brow tick
    spr.drawWideLine(p0x + static_cast<int16_t>(std::lround(dir * 2.0f * scale)), p0y - sc(7.0f, scale),
                     p1x, p1y - sc(5.5f, scale), thin, creaseCol, bgCol);
    spr.drawWideLine(p1x, p1y - sc(5.5f, scale),
                     p2x, p2y - sc(5.5f, scale), thin, creaseCol, bgCol);
    spr.drawWideLine(p0x - static_cast<int16_t>(std::lround(dir * 1.0f * scale)), ey - sc(16.0f, scale),
                     p0x + static_cast<int16_t>(std::lround(dir * 3.0f * scale)), ey - sc(20.0f, scale),
                     thin, creaseCol, bgCol);
}

void drawAnimeOpenEye(DottieCanvas& spr, int16_t ex, int16_t ey, int16_t irisOffX, int16_t irisOffY,
                      float dir, float scale, float sparklePulse, bool shocked,
                      uint16_t scleraCol, uint16_t irisDark, uint16_t irisGlow,
                      uint16_t sparkleCol, uint16_t lashCol, uint16_t bgCol) {
    const int16_t ew = scMin1(36.0f, scale);
    const int16_t eh = scMin1(38.0f, scale);
    const int16_t left = ex - ew / 2;
    const int16_t top = ey - eh / 2;
    const int16_t rad = scMin1(16.0f, scale);

    // White glossy sclera
    spr.fillSmoothRoundRect(left, top, ew, eh, rad, scleraCol, bgCol);

    // Midnight-blue iris inside sclera (tracks offX/offY)
    const int16_t irisW = scMin1(26.0f, scale);
    const int16_t irisH = scMin1(30.0f, scale);
    const int16_t ix = ex + irisOffX / 3;
    const int16_t iy = ey + sc(1.5f, scale) + irisOffY / 3;
    spr.fillSmoothRoundRect(ix - irisW / 2, iy - irisH / 2, irisW, irisH, scMin1(12.0f, scale), irisDark, scleraCol);

    // Lower iris crescent shimmer
    const int16_t glowR = scMin1(8.0f, scale);
    spr.fillSmoothCircle(ix, iy + sc(7.0f, scale), glowR, irisGlow, irisDark);
    spr.fillSmoothCircle(ix, iy + sc(3.5f, scale), scMin1(6.5f, scale), irisDark, irisGlow);

    if (shocked) {
        // Surprised ring pupil on hard braking
        const int16_t pr = scMin1(4.5f, scale);
        spr.fillSmoothCircle(ix, iy, pr, sparkleCol, irisDark);
        spr.fillSmoothCircle(ix, iy, std::max<int16_t>(1, pr - scMin1(2.0f, scale)), irisDark, sparkleCol);
    } else {
        // Large upper-left specular catchlight + small lower-left dot
        spr.fillSmoothCircle(ix - sc(5.5f, scale), iy - sc(5.5f, scale), scMin1(5.2f, scale), scleraCol, irisDark);
        spr.fillSmoothCircle(ix - sc(7.5f, scale), iy + sc(6.5f, scale), scMin1(2.2f, scale), scleraCol, irisDark);

        // Two bright yellow 4-point sparkle stars
        const int16_t bigOuter = scMin1(7.5f * sparklePulse, scale);
        const int16_t bigInner = scMin1(2.0f * sparklePulse, scale);
        drawFourPointStar(spr, ix + sc(4.5f, scale), iy + sc(0.5f, scale), bigOuter, bigInner, sparkleCol);

        const int16_t smOuter = scMin1(4.0f * sparklePulse, scale);
        const int16_t smInner = scMin1(1.1f * sparklePulse, scale);
        drawFourPointStar(spr, ix - sc(3.0f, scale), iy + sc(6.5f, scale), smOuter, smInner, sparkleCol);
    }

    // Thick arched upper lash + outward winged lashes
    const float lashThick = static_cast<float>(scMin1(3.6f, scale));
    const float lashThin = static_cast<float>(scMin1(1.4f, scale));
    const int16_t lInX = ex - static_cast<int16_t>(std::lround(dir * 16.0f * scale));
    const int16_t lMidX = ex;
    const int16_t lOutX = ex + static_cast<int16_t>(std::lround(dir * 18.0f * scale));
    const int16_t lTopY = top + sc(1.0f, scale);

    spr.drawWideLine(lInX, top + sc(10.0f, scale), lMidX - static_cast<int16_t>(std::lround(dir * 6.0f * scale)),
                     lTopY, lashThick * 0.85f, lashCol, bgCol);
    spr.drawWideLine(lMidX - static_cast<int16_t>(std::lround(dir * 6.0f * scale)), lTopY,
                     lMidX + static_cast<int16_t>(std::lround(dir * 7.0f * scale)), lTopY,
                     lashThick, lashCol, bgCol);
    spr.drawWideLine(lMidX + static_cast<int16_t>(std::lround(dir * 7.0f * scale)), lTopY,
                     lOutX, top + sc(11.0f, scale), lashThick * 0.9f, lashCol, bgCol);

    // Winged outer lash flicks
    spr.drawWideLine(lOutX - static_cast<int16_t>(std::lround(dir * 2.0f * scale)), top + sc(10.0f, scale),
                     lOutX + static_cast<int16_t>(std::lround(dir * 7.0f * scale)), top + sc(8.0f, scale),
                     lashThin * 1.4f, lashCol, bgCol);
    spr.drawWideLine(lOutX - static_cast<int16_t>(std::lround(dir * 4.0f * scale)), top + sc(5.0f, scale),
                     lOutX + static_cast<int16_t>(std::lround(dir * 4.0f * scale)), top + sc(2.0f, scale),
                     lashThin * 1.2f, lashCol, bgCol);

    // Upper double-lid crease + lower lash curve
    spr.drawWideLine(lInX + static_cast<int16_t>(std::lround(dir * 3.0f * scale)), top - sc(2.0f, scale),
                     lOutX - static_cast<int16_t>(std::lround(dir * 3.0f * scale)), top - sc(2.0f, scale),
                     lashThin, lashCol, bgCol);
    spr.drawWideLine(ex - sc(9.0f, scale), top + eh + sc(1.5f, scale),
                     ex + sc(9.0f, scale), top + eh + sc(1.5f, scale),
                     lashThin, lashCol, bgCol);
}

void drawAnimeMouth(DottieCanvas& spr, int16_t mx, int16_t my, float scale, const PersonalityOutput& p,
                    const ThemePalette& pal, uint16_t scleraCol, uint32_t nowMs) {
    const uint16_t outlineCol = (p.state == ReactionState::HardBrake || p.state == ReactionState::Scared)
                                    ? pal.alert
                                    : (p.state == ReactionState::Surprised ? pal.warn : pal.text);
    const uint16_t cavityCol = 0x8008;  // RGB332-safe dark berry
    const uint16_t tongueCol = pal.blush;
    const float stroke = static_cast<float>(scMin1(2.0f, scale));

    if (p.state == ReactionState::Scared) {
        // Wavy panicked open anime mouth
        const int16_t mw = scMin1(24.0f, scale);
        const int16_t mh = scMin1(13.0f, scale);
        spr.fillSmoothRoundRect(mx - mw / 2, my - sc(2.0f, scale), mw, mh, mh / 2, cavityCol, pal.bg);
        const int16_t segW = scMin1(5.0f, scale);
        for (int i = -2; i < 2; ++i) {
            const int16_t x0 = mx + i * segW;
            const int16_t x1 = mx + (i + 1) * segW;
            const int16_t y0 = my + sc(2.0f, scale) + ((i & 1) ? -2 : 2);
            const int16_t y1 = my + sc(2.0f, scale) + ((i & 1) ? 2 : -2);
            spr.drawWideLine(x0, y0, x1, y1, stroke, outlineCol, cavityCol);
        }
        return;
    }

    if (p.state == ReactionState::Surprised) {
        // Tall startled anime gasp mouth with tiny tongue
        const int16_t mw = scMin1(16.0f, scale);
        const int16_t mh = scMin1(19.0f, scale);
        spr.fillSmoothRoundRect(mx - mw / 2, my - sc(3.0f, scale), mw, mh, mw / 2, cavityCol, pal.bg);
        spr.fillSmoothCircle(mx, my + sc(8.0f, scale), scMin1(4.5f, scale), tongueCol, cavityCol);
        spr.drawWideLine(mx - mw / 3, my - sc(3.0f, scale), mx + mw / 3, my - sc(3.0f, scale),
                         stroke, outlineCol, pal.bg);
        return;
    }

    if (p.state == ReactionState::Dancing) {
        if (p.danceVariant == 0u) {
            drawDanceEqualizer(spr, mx, my + sc(2.0f, scale), scale, p.pose.hudIntensity, nowMs, pal.accent, pal.bg);
            return;
        } else if (p.danceVariant == 2u) {
            drawDanceRaveWave(spr, mx, my + sc(2.0f, scale), scale, p.pose.hudIntensity, nowMs, pal.accent, pal.warn, pal.bg);
            return;
        }
        // Dance 2 (Groove) falls through to cute open D-shaped anime smile with teeth + tongue!
    }

    if (p.state == ReactionState::HardBrake) {
        const int16_t mr = scMin1(8.0f, scale);
        spr.fillSmoothCircle(mx, my + sc(3.0f, scale), mr, outlineCol, pal.bg);
        spr.fillSmoothCircle(mx, my + sc(3.0f, scale), std::max<int16_t>(1, mr - scMin1(2.0f, scale)),
                             cavityCol, outlineCol);
        return;
    }

    if (p.state == ReactionState::ChimeParked) {
        const int16_t mr = scMin1(4.5f, scale);
        spr.fillSmoothCircle(mx, my + sc(2.0f, scale), mr, pal.accent, pal.bg);
        spr.fillSmoothCircle(mx, my + sc(2.0f, scale), std::max<int16_t>(1, mr - scMin1(2.0f, scale)),
                             pal.bg, pal.accent);
        return;
    }

    if (p.state == ReactionState::ChimeDriving) {
        const int16_t hw = scMin1(10.0f, scale);
        const int16_t dip = scMin1(4.0f, scale);
        spr.drawWideLine(mx - hw, my + dip, mx, my - dip / 2, stroke, pal.warn, pal.bg);
        spr.drawWideLine(mx, my - dip / 2, mx + hw, my + dip, stroke, pal.warn, pal.bg);
        return;
    }

    if (p.state == ReactionState::Sleepy) {
        spr.fillSmoothCircle(mx, my + sc(2.0f, scale), scMin1(3.5f, scale), outlineCol, pal.bg);
        return;
    }

    if (p.state == ReactionState::HardCornerLeft || p.state == ReactionState::HardCornerRight) {
        const float dx = (p.state == ReactionState::HardCornerLeft) ? -1.0f : 1.0f;
        spr.drawWideLine(mx - sc(10.0f, scale), my + sc(2.0f * dx, scale),
                         mx, my + sc(4.0f, scale), stroke, outlineCol, pal.bg);
        spr.drawWideLine(mx, my + sc(4.0f, scale),
                         mx + sc(10.0f, scale), my - sc(3.0f * dx, scale), stroke, outlineCol, pal.bg);
        return;
    }

    // Cute open D-shaped anime smile with white upper teeth and pink tongue
    const int16_t mw = scMin1(24.0f, scale);
    const int16_t mh = scMin1(15.0f + 3.0f * p.pose.hudIntensity, scale);
    const int16_t mLeft = mx - mw / 2;
    const int16_t mTop = my - sc(3.0f, scale);

    spr.fillSmoothRoundRect(mLeft, mTop, mw, mh, mh / 2, cavityCol, pal.bg);
    // Flat upper lip cutoff
    spr.fillRect(mLeft - 1, mTop - sc(3.0f, scale), mw + 2, mh / 3 + sc(2.0f, scale), pal.bg);
    // White upper teeth strip
    const int16_t teethY = mTop + mh / 3 - scMin1(1.0f, scale);
    const int16_t teethH = scMin1(3.0f, scale);
    spr.fillRect(mLeft + sc(3.0f, scale), teethY, mw - sc(6.0f, scale), teethH, scleraCol);
    // Pink tongue at bottom of mouth
    const int16_t tongueW = mw - sc(6.0f, scale);
    const int16_t tongueH = std::max<int16_t>(3, mh / 2 - sc(1.0f, scale));
    spr.fillSmoothRoundRect(mx - tongueW / 2, mTop + mh - tongueH - scMin1(1.0f, scale),
                            tongueW, tongueH, tongueH / 2, tongueCol, cavityCol);
    // Crisp top smile line
    spr.drawWideLine(mLeft + sc(1.0f, scale), teethY, mLeft + mw - sc(1.0f, scale), teethY,
                     stroke, outlineCol, pal.bg);
}

void drawAnimeFace(DottieCanvas& spr, int16_t faceCx, int16_t faceCy, float faceScale,
                   const PersonalityOutput& p, const ThemePalette& pal, uint32_t nowMs, bool drawIcons) {
    const int16_t jitterX = (p.state == ReactionState::Scared)
                              ? sc(std::sin(static_cast<float>(nowMs % 114u) / 114.0f * kTwoPi) * 3.5f, faceScale)
                              : 0;
    const int16_t offX = sc(p.pose.eyeOffsetX * 14.0f, faceScale) + jitterX;
    const int16_t offY = sc(p.pose.eyeOffsetY * 10.0f, faceScale);
    const int16_t bounceY = sc(p.pose.bounceY * 12.0f, faceScale);

    const int16_t eyeSpread = sc(33.0f, faceScale);
    const int16_t leftEyeX = faceCx - eyeSpread + offX / 2;
    const int16_t rightEyeX = faceCx + eyeSpread + offX / 2;
    const int16_t eyeY = faceCy - sc(10.0f, faceScale) + offY / 2 + bounceY;
    const int16_t browY = eyeY - sc(p.state == ReactionState::Surprised ? 31.0f : 27.0f, faceScale);

    const uint16_t scleraCol = pal.text;  // 0xFFFF day, 0xCE79 night (RGB332-safe)
    const uint16_t irisDark = 0x0118;     // RGB332-safe midnight navy-blue
    const uint16_t sparkleCol = 0xFFE0;   // golden-yellow
    const uint16_t lashCol = (p.state == ReactionState::HardBrake || p.state == ReactionState::Scared)
                                 ? pal.alert
                                 : ((p.state == ReactionState::Surprised || p.state == ReactionState::ChimeDriving)
                                        ? pal.warn
                                        : pal.accent);

    // Eyebrows
    drawAnimeBrow(spr, leftEyeX, browY, -1.0f, p.pose.lidTilt, faceScale, lashCol, pal.bg);
    drawAnimeBrow(spr, rightEyeX, browY, 1.0f, p.pose.lidTilt, faceScale, lashCol, pal.bg);

    const bool happyCrescent = (p.state == ReactionState::Dancing && p.danceVariant == 0u) ||
                               (p.state == ReactionState::Idle && p.mood == IdleMood::Happy &&
                                !p.pose.blinking && p.pose.lidBottom >= 0.12f) ||
                               (p.pose.lidTop >= 0.85f);
    const bool grooveWink = (p.state == ReactionState::Dancing && p.danceVariant == 1u &&
                             ((nowMs / 480u) % 4u == 2u));

    if (p.state == ReactionState::Sleepy) {
        const float thick = static_cast<float>(scMin1(3.0f, faceScale));
        spr.drawWideLine(leftEyeX - sc(14.0f, faceScale), eyeY, leftEyeX + sc(14.0f, faceScale),
                         eyeY + sc(4.0f, faceScale), thick, lashCol, pal.bg);
        spr.drawWideLine(rightEyeX - sc(14.0f, faceScale), eyeY + sc(4.0f, faceScale),
                         rightEyeX + sc(14.0f, faceScale), eyeY, thick, lashCol, pal.bg);
    } else if (happyCrescent) {
        drawAnimeHappyEye(spr, leftEyeX, eyeY, -1.0f, faceScale, lashCol, pal.muted, pal.bg);
        drawAnimeHappyEye(spr, rightEyeX, eyeY, 1.0f, faceScale, lashCol, pal.muted, pal.bg);
    } else {
        const float pulse = 0.92f + 0.12f * std::sin(static_cast<float>(nowMs % 900u) / 900.0f * kTwoPi);
        const bool shocked = (p.state == ReactionState::HardBrake || p.state == ReactionState::Scared);
        drawAnimeOpenEye(spr, leftEyeX, eyeY, offX, offY, -1.0f, faceScale, pulse, shocked,
                         scleraCol, irisDark, pal.accent, sparkleCol, lashCol, pal.bg);
        if (grooveWink) {
            drawAnimeHappyEye(spr, rightEyeX, eyeY, 1.0f, faceScale, lashCol, pal.muted, pal.bg);
        } else {
            drawAnimeOpenEye(spr, rightEyeX, eyeY, offX, offY, 1.0f, faceScale, pulse, shocked,
                             scleraCol, irisDark, pal.accent, sparkleCol, lashCol, pal.bg);
        }
    }

    // Diagonal pink blush hatch strokes on happy / dancing / curious / accel states
    if (p.state == ReactionState::Dancing || p.state == ReactionState::HardAccel ||
        (p.state == ReactionState::Idle && (p.mood == IdleMood::Happy || p.mood == IdleMood::Curious))) {
        const float blushStroke = static_cast<float>(scMin1(1.6f, faceScale));
        const int16_t blushY = eyeY + sc(22.0f, faceScale);
        for (int i = -1; i <= 2; ++i) {
            const int16_t dx = sc(static_cast<float>(i) * 5.5f, faceScale);
            spr.drawWideLine(leftEyeX + dx - sc(2.0f, faceScale), blushY + sc(3.5f, faceScale),
                             leftEyeX + dx + sc(2.0f, faceScale), blushY - sc(3.5f, faceScale),
                             blushStroke, pal.blush, pal.bg);
            spr.drawWideLine(rightEyeX + dx - sc(2.0f, faceScale), blushY + sc(3.5f, faceScale),
                             rightEyeX + dx + sc(2.0f, faceScale), blushY - sc(3.5f, faceScale),
                             blushStroke, pal.blush, pal.bg);
        }
    }

    // Tiny anime nose
    const int16_t noseX = faceCx + offX / 3;
    const int16_t noseY = faceCy + sc(10.0f, faceScale) + offY / 3 + bounceY;
    spr.drawWideLine(noseX + sc(1.0f, faceScale), noseY - sc(2.5f, faceScale),
                     noseX - sc(1.0f, faceScale), noseY + sc(2.5f, faceScale),
                     static_cast<float>(scMin1(1.5f, faceScale)), pal.muted, pal.bg);

    // Open smile / reactive anime mouth
    const int16_t mouthX = faceCx + offX / 2;
    const int16_t mouthY = faceCy + sc(29.0f, faceScale) + offY / 2 + bounceY;
    drawAnimeMouth(spr, mouthX, mouthY, faceScale, p, pal, scleraCol, nowMs);

    if (drawIcons) {
        drawFaceIcons(spr, faceCx, faceCy, faceScale, p, pal, nowMs);
    }
}

void drawBuddyFace(DottieCanvas& spr, int16_t faceCx, int16_t faceCy, float faceScale,
                   const PersonalityOutput& p, const ThemePalette& pal, uint32_t nowMs, bool drawIcons,
                   bool useCustomEye) {
    const int16_t jitterX = (p.state == ReactionState::Scared)
                              ? sc(std::sin(static_cast<float>(nowMs % 114u) / 114.0f * kTwoPi) * 3.5f, faceScale)
                              : 0;
    const int16_t offX = sc(p.pose.eyeOffsetX * 16.0f, faceScale) + jitterX;
    const int16_t offY = sc(p.pose.eyeOffsetY * 12.0f, faceScale);
    const int16_t bounceY = sc(p.pose.bounceY * 12.0f, faceScale);

    const int16_t eyeSpread = sc(35.0f, faceScale);
    const int16_t eyeXs[2] = {
        static_cast<int16_t>(faceCx - eyeSpread + offX),
        static_cast<int16_t>(faceCx + eyeSpread + offX)
    };
    const int16_t eyeY = faceCy - sc(10.0f, faceScale) + offY + bounceY;

    const bool isAlert = (p.state == ReactionState::HardBrake || p.state == ReactionState::Scared);
    const bool isWarn = (p.state == ReactionState::Surprised || p.state == ReactionState::ChimeDriving);
    const uint16_t accentCol = isAlert ? pal.alert : (isWarn ? pal.warn : pal.accent);
    const uint16_t haloCol = dimColor565(accentCol, 0.50f);
    const uint16_t coreCol = isAlert ? pal.alert : (isWarn ? pal.warn : (useCustomEye ? pal.eye : pal.text));

    int16_t ew = scMin1(24.0f * p.pose.eyeScaleX, faceScale);
    int16_t eh = scMin1(32.0f * p.pose.eyeScaleY, faceScale);
    if (p.state == ReactionState::Sleepy) {
        eh = scMin1(8.0f, faceScale);
    } else if (p.state == ReactionState::Surprised) {
        eh = scMin1(38.0f, faceScale);
    } else if (p.state == ReactionState::Scared) {
        ew = scMin1(26.0f, faceScale);
        eh = scMin1(36.0f, faceScale);
    }

    const int16_t pad = scMin1(3.0f, faceScale);

    const bool grooveWink = (p.state == ReactionState::Dancing && p.danceVariant == 1u &&
                             ((nowMs / 480u) % 4u == 2u));
    const bool raveStars = (p.state == ReactionState::Dancing && p.danceVariant == 2u);

    for (int i = 0; i < 2; ++i) {
        const int16_t ex = eyeXs[i];
        const bool isLeft = (i == 0);
        const bool narrowTurn = (p.state == ReactionState::HardCornerLeft && isLeft) ||
                                (p.state == ReactionState::HardCornerRight && !isLeft);
        const int16_t eyeH = narrowTurn ? std::max<int16_t>(4, static_cast<int16_t>(std::lround(eh * 0.85f))) : eh;
        const int16_t left = ex - ew / 2;
        const int16_t top = eyeY - eyeH / 2;

        if (p.state == ReactionState::HardBrake) {
            // Bold > < bracing chevron eyes in alert red — unmistakable from any angle
            const int16_t cw = scMin1(11.0f, faceScale);
            const int16_t ch = scMin1(10.0f, faceScale);
            const float chevStroke = static_cast<float>(scMin1(4.2f, faceScale));
            const int16_t tipX = isLeft ? (ex + cw / 2) : (ex - cw / 2);
            const int16_t armX = isLeft ? (ex - cw / 2) : (ex + cw / 2);
            spr.drawWideLine(armX, eyeY - ch, tipX, eyeY, chevStroke + 2.0f, haloCol, pal.bg);
            spr.drawWideLine(armX, eyeY + ch, tipX, eyeY, chevStroke + 2.0f, haloCol, pal.bg);
            spr.drawWideLine(armX, eyeY - ch, tipX, eyeY, chevStroke, coreCol, haloCol);
            spr.drawWideLine(armX, eyeY + ch, tipX, eyeY, chevStroke, coreCol, haloCol);
            continue;
        }

        if (p.pose.lidTop >= 0.85f || (grooveWink && !isLeft)) {
            const int16_t barH = scMin1(4.0f, faceScale);
            spr.fillSmoothRoundRect(left, eyeY - barH / 2, ew, barH, std::max<int16_t>(1, barH / 2), coreCol, pal.bg);
            continue;
        }

        // Soft theme-colored glow halo + crisp core pill
        const uint16_t eyeHalo = (raveStars && ((nowMs / 180u) & 1u)) ? pal.warn : haloCol;
        const int16_t curPillRad = std::max<int16_t>(1, std::min(ew, eyeH) / 2);
        const int16_t curHaloRad = std::max<int16_t>(1, std::min<int16_t>(ew + pad * 2, eyeH + pad * 2) / 2);
        spr.fillSmoothRoundRect(left - pad, top - pad, ew + pad * 2, eyeH + pad * 2, curHaloRad, eyeHalo, pal.bg);
        spr.fillSmoothRoundRect(left, top, ew, eyeH, curPillRad, coreCol, eyeHalo);

        // Top eyelid cutout
        if (p.state != ReactionState::Sleepy && p.pose.lidTop > 0.05f) {
            const int16_t coverH = static_cast<int16_t>(std::lround(clampf(p.pose.lidTop, 0.0f, 1.0f) * eyeH));
            spr.fillRect(left - pad - 1, top - pad - 1, ew + pad * 2 + 2, coverH + pad + 1, pal.bg);
        }

        // Angled brow/lid tilt cutout
        if (std::fabs(p.pose.lidTilt) > 0.05f) {
            const float tiltPx = clampf(p.pose.lidTilt, -0.6f, 0.6f) * static_cast<float>(eyeH) * 0.45f;
            const int16_t lidBaseY = top + static_cast<int16_t>(std::lround(clampf(p.pose.lidTop, 0.0f, 0.8f) * eyeH));
            const int16_t innerX = isLeft ? (left + ew + pad + 1) : (left - pad - 1);
            const int16_t outerX = isLeft ? (left - pad - 1) : (left + ew + pad + 1);
            const int16_t drop = static_cast<int16_t>(std::lround(std::fabs(tiltPx)));
            if (tiltPx > 0.0f) {
                spr.fillTriangle(outerX, lidBaseY - pad - 1, innerX, lidBaseY - pad - 1, innerX, lidBaseY + drop, pal.bg);
            } else {
                spr.fillTriangle(outerX, lidBaseY - pad - 1, innerX, lidBaseY - pad - 1, outerX, lidBaseY + drop, pal.bg);
            }
        }

        // Bottom cheek push-up cutout for happy squint (never on alert or sleepy states)
        if (p.state != ReactionState::Sleepy && p.pose.lidBottom > 0.08f && !isAlert) {
            const int16_t pushH = static_cast<int16_t>(std::lround(clampf(p.pose.lidBottom, 0.0f, 0.5f) * eyeH));
            const int16_t maskY = top + eyeH - pushH;
            spr.fillSmoothRoundRect(left - pad - 1, maskY, ew + pad * 2 + 2, pushH + pad + curPillRad + 2,
                                    curPillRad, pal.bg, pal.bg);
        }

        // Dark trembling pupil dot when Scared, or 4-point star glint during Rave dance
        if (p.state == ReactionState::Scared) {
            spr.fillSmoothCircle(ex, eyeY, scMin1(4.0f, faceScale), pal.bg, coreCol);
        } else if (raveStars) {
            const uint16_t starCol = ((nowMs / 160u) & 1u) ? pal.warn : pal.accent;
            drawFourPointStar(spr, ex, eyeY, scMin1(7.0f, faceScale), scMin1(2.2f, faceScale), starCol);
        }
    }

    // Signature BuddyFace lower status / voice / mouth indicator
    const int16_t mouthX = faceCx + offX / 2;
    const int16_t mouthY = faceCy + sc(30.0f, faceScale) + offY / 2 + bounceY;
    const float stroke = static_cast<float>(scMin1(2.5f, faceScale));

    if (p.state == ReactionState::Dancing) {
        if (p.danceVariant == 1u) {
            // Dance 2: Groove U-smile + twin bobbing accent dots
            const int16_t hw = scMin1(12.0f, faceScale);
            const int16_t mw = scMin1(5.0f, faceScale);
            const int16_t drop = scMin1(6.0f, faceScale);
            spr.drawWideLine(mouthX - hw, mouthY - drop / 2, mouthX - mw, mouthY + drop / 2, stroke, accentCol, pal.bg);
            spr.drawWideLine(mouthX - mw, mouthY + drop / 2, mouthX + mw, mouthY + drop / 2, stroke, accentCol, pal.bg);
            spr.drawWideLine(mouthX + mw, mouthY + drop / 2, mouthX + hw, mouthY - drop / 2, stroke, accentCol, pal.bg);
            const int16_t dotR = scMin1(3.0f, faceScale);
            const int16_t dotBob = sc(std::sin(static_cast<float>(nowMs) * 0.013f) * 3.0f, faceScale);
            spr.fillSmoothCircle(mouthX - sc(18.0f, faceScale), mouthY + dotBob, dotR, pal.warn, pal.bg);
            spr.fillSmoothCircle(mouthX + sc(18.0f, faceScale), mouthY - dotBob, dotR, pal.warn, pal.bg);
        } else if (p.danceVariant == 2u) {
            drawDanceRaveWave(spr, mouthX, mouthY, faceScale, p.pose.hudIntensity, nowMs, accentCol, pal.warn, pal.bg);
        } else {
            drawDanceEqualizer(spr, mouthX, mouthY, faceScale, p.pose.hudIntensity, nowMs, accentCol, pal.bg);
        }
    } else if (p.state == ReactionState::Idle && p.mood == IdleMood::Curious) {
        const int16_t spacing = scMin1(12.0f, faceScale);
        const int16_t dotR = scMin1(3.0f, faceScale);
        const uint32_t activeDot = (nowMs / 280u) % 3u;
        for (int i = -1; i <= 1; ++i) {
            const uint16_t dotCol = (static_cast<uint32_t>(i + 1) == activeDot) ? accentCol : pal.muted;
            spr.fillSmoothCircle(mouthX + i * spacing, mouthY, dotR, dotCol, pal.bg);
        }
    } else if (p.state == ReactionState::Scared) {
        drawScaredMouth(spr, mouthX, mouthY, faceScale, pal.alert, pal.bg);
    } else if (p.state == ReactionState::Surprised) {
        const int16_t mr = scMin1(7.5f, faceScale);
        spr.fillSmoothCircle(mouthX, mouthY, mr, pal.warn, pal.bg);
        spr.fillSmoothCircle(mouthX, mouthY, std::max<int16_t>(1, mr - scMin1(2.5f, faceScale)), pal.bg, pal.warn);
    } else if (p.state == ReactionState::HardBrake) {
        drawBracingFrown(spr, mouthX, mouthY, faceScale, nowMs, pal.alert, pal.bg);
    } else if (p.state == ReactionState::HardAccel) {
        // Pulsing 3-segment turbo boost bar
        const int16_t barW = scMin1(28.0f + 12.0f * clampf(p.pose.hudIntensity, 0.0f, 1.0f), faceScale);
        const int16_t barH = scMin1(6.0f, faceScale);
        const uint16_t pulseCol = ((nowMs / 120u) & 1u) ? pal.warn : accentCol;
        spr.fillSmoothRoundRect(mouthX - barW / 2, mouthY - barH / 2, barW, barH,
                                std::max<int16_t>(1, barH / 2), accentCol, pal.bg);
        spr.fillSmoothRoundRect(mouthX - barW / 4, mouthY - barH / 2, barW / 2, barH,
                                std::max<int16_t>(1, barH / 2), pulseCol, accentCol);
    } else if (p.state == ReactionState::HighSpeed) {
        const int16_t barW = scMin1(24.0f + 16.0f * clampf(p.pose.hudIntensity, 0.0f, 1.0f), faceScale);
        const int16_t barH = scMin1(5.0f, faceScale);
        spr.fillSmoothRoundRect(mouthX - barW / 2, mouthY - barH / 2, barW, barH,
                                std::max<int16_t>(1, barH / 2), accentCol, pal.bg);
    } else if (p.state == ReactionState::HardCornerLeft || p.state == ReactionState::HardCornerRight) {
        const float dx = (p.state == ReactionState::HardCornerLeft) ? -1.0f : 1.0f;
        spr.drawWideLine(mouthX - sc(10.0f, faceScale), mouthY + sc(2.5f * dx, faceScale),
                         mouthX + sc(10.0f, faceScale), mouthY - sc(2.5f * dx, faceScale),
                         stroke, accentCol, pal.bg);
    } else if (p.state == ReactionState::ChimeDriving) {
        const int16_t hw = scMin1(10.0f, faceScale);
        const int16_t dip = scMin1(4.0f, faceScale);
        spr.drawWideLine(mouthX - hw, mouthY + dip, mouthX, mouthY - dip / 2, stroke, pal.warn, pal.bg);
        spr.drawWideLine(mouthX, mouthY - dip / 2, mouthX + hw, mouthY + dip, stroke, pal.warn, pal.bg);
    } else if (p.state == ReactionState::ChimeParked) {
        const int16_t mr = scMin1(5.0f, faceScale);
        spr.fillSmoothCircle(mouthX, mouthY, mr, pal.accent, pal.bg);
        spr.fillSmoothCircle(mouthX, mouthY, std::max<int16_t>(1, mr - scMin1(2.0f, faceScale)), pal.bg, pal.accent);
    } else if (p.state == ReactionState::Sleepy) {
        spr.fillSmoothCircle(mouthX, mouthY, scMin1(3.0f, faceScale), pal.muted, pal.bg);
    } else {
        // Minimalist smooth U-arc smile
        const int16_t hw = scMin1(12.0f, faceScale);
        const int16_t mw = scMin1(5.0f, faceScale);
        const int16_t drop = scMin1(5.0f, faceScale);
        spr.drawWideLine(mouthX - hw, mouthY - drop / 2, mouthX - mw, mouthY + drop / 2, stroke, accentCol, pal.bg);
        spr.drawWideLine(mouthX - mw, mouthY + drop / 2, mouthX + mw, mouthY + drop / 2, stroke, accentCol, pal.bg);
        spr.drawWideLine(mouthX + mw, mouthY + drop / 2, mouthX + hw, mouthY - drop / 2, stroke, accentCol, pal.bg);
    }

    if (drawIcons) {
        drawFaceIcons(spr, faceCx, faceCy, faceScale, p, pal, nowMs);
    }
}

void drawDottieFace(DottieCanvas& spr, int16_t faceCx, int16_t faceCy, float faceScale,
                    const PersonalityOutput& p, const ThemePalette& pal, FaceStyle faceStyle,
                    uint32_t nowMs, bool drawIcons, bool useCustomEye) {
    if (faceStyle == FaceStyle::Anime) {
        drawAnimeFace(spr, faceCx, faceCy, faceScale, p, pal, nowMs, drawIcons);
        return;
    }
    if (faceStyle == FaceStyle::Buddy) {
        drawBuddyFace(spr, faceCx, faceCy, faceScale, p, pal, nowMs, drawIcons, useCustomEye);
        return;
    }

    const int16_t jitterX = (p.state == ReactionState::Scared)
                              ? sc(std::sin(static_cast<float>(nowMs) * 0.055f) * 3.5f, faceScale)
                              : 0;
    const int16_t offX = sc(p.pose.eyeOffsetX * 16.0f, faceScale) + jitterX;
    const int16_t offY = sc(p.pose.eyeOffsetY * 12.0f, faceScale);
    const int16_t bounceY = sc(p.pose.bounceY * 14.0f, faceScale);

    const int16_t eyeSpread = sc(32.0f, faceScale);
    const int16_t ew = scMin1(30.0f * p.pose.eyeScaleX, faceScale);
    const int16_t eh = scMin1(36.0f * p.pose.eyeScaleY, faceScale);
    const int16_t eyeRadius = scMin1(10.0f, faceScale);

    const int16_t leftEyeX = faceCx - eyeSpread + offX;
    const int16_t rightEyeX = faceCx + eyeSpread + offX;
    const int16_t eyeY = faceCy - sc(8.0f, faceScale) + offY + bounceY;

    const bool isAlert = (p.state == ReactionState::HardBrake || p.state == ReactionState::Scared);
    const uint16_t eyeColor = isAlert
                                  ? pal.alert
                                  : ((p.state == ReactionState::Surprised || p.state == ReactionState::ChimeDriving)
                                         ? pal.warn
                                         : pal.eye);

    const float lidBot = isAlert ? 0.0f : p.pose.lidBottom;
    const int16_t leftEh = (p.state == ReactionState::HardCornerLeft)
                               ? std::max<int16_t>(4, static_cast<int16_t>(std::lround(eh * 0.86f)))
                               : eh;
    const int16_t rightEh = (p.state == ReactionState::HardCornerRight)
                                ? std::max<int16_t>(4, static_cast<int16_t>(std::lround(eh * 0.86f)))
                                : eh;

    const bool grooveWink = (p.state == ReactionState::Dancing && p.danceVariant == 1u &&
                             ((nowMs / 480u) % 4u == 2u));
    drawEye(spr, leftEyeX, eyeY, ew, leftEh, eyeRadius,
            p.pose.lidTop, lidBot, p.pose.lidTilt, true, eyeColor, pal.bg, faceScale);
    drawEye(spr, rightEyeX, eyeY, ew, rightEh, eyeRadius,
            grooveWink ? 0.95f : p.pose.lidTop, lidBot, p.pose.lidTilt, false, eyeColor, pal.bg, faceScale);

    // Tiny trembling dark pupils when Scared, or golden sparkle stars during Rave dance
    if (p.pose.lidTop < 0.85f) {
        if (p.state == ReactionState::Scared) {
            const int16_t pr = scMin1(4.5f, faceScale);
            spr.fillSmoothCircle(leftEyeX, eyeY, pr, pal.bg, eyeColor);
            spr.fillSmoothCircle(rightEyeX, eyeY, pr, pal.bg, eyeColor);
        } else if (p.state == ReactionState::Dancing && p.danceVariant == 2u) {
            const uint16_t starCol = ((nowMs / 160u) & 1u) ? pal.warn : pal.bg;
            drawFourPointStar(spr, leftEyeX, eyeY, scMin1(7.0f, faceScale), scMin1(2.2f, faceScale), starCol);
            drawFourPointStar(spr, rightEyeX, eyeY, scMin1(7.0f, faceScale), scMin1(2.2f, faceScale), starCol);
        }
    }

    // Blush cheeks on happy/dancing/curious states
    if (p.state == ReactionState::Dancing ||
        (p.state == ReactionState::Idle && (p.mood == IdleMood::Happy || p.mood == IdleMood::Curious))) {
        const int16_t blushR = scMin1(6.0f, faceScale);
        const int16_t blushY = eyeY + eh / 2 + sc(5.0f, faceScale);
        spr.fillSmoothCircle(leftEyeX - sc(10.0f, faceScale), blushY, blushR, pal.blush, pal.bg);
        spr.fillSmoothCircle(rightEyeX + sc(10.0f, faceScale), blushY, blushR, pal.blush, pal.bg);
    }

    // Dynamic mouth
    const int16_t mouthX = faceCx + offX / 2;
    const int16_t mouthY = faceCy + sc(26.0f, faceScale) + offY / 2 + bounceY;
    drawMouth(spr, mouthX, mouthY, faceScale, p, pal, nowMs);

    if (drawIcons) {
        drawFaceIcons(spr, faceCx, faceCy, faceScale, p, pal, nowMs);
    }
}

void drawCompanionHudRing(DottieCanvas& spr, int16_t cx, int16_t cy, int16_t r, float scale,
                          const PersonalityOutput& p, const SensorSnapshot& snap,
                          const ThemePalette& pal, uint32_t nowMs) {
    const int16_t rOut = r - scMin1(2.0f, scale);
    const int16_t rIn = r - scMin1(10.0f, scale);
    drawFullRingTrack(spr, cx, cy, rOut, rIn, pal.track, pal.bg);

    const float intensity = clampf(p.pose.hudIntensity, 0.0f, 1.0f);

    if (p.state == ReactionState::Scared) {
        const float pulse = 0.5f + 0.5f * fastSinDeg(static_cast<float>(nowMs % 280u) * (360.0f / 280.0f));
        const float halfSpan = 95.0f + 30.0f * pulse;
        drawFastArc(spr, cx, cy, rOut, rIn, 180.0f - halfSpan, 2.0f * halfSpan,
                    (pulse >= 0.5f) ? pal.alert : pal.warn, pal.bg, true);
    } else if (p.state == ReactionState::Surprised) {
        drawFastArc(spr, cx, cy, rOut, rIn, 120.0f, 120.0f, pal.warn, pal.bg, true);
    } else if (p.state == ReactionState::ChimeDriving) {
        const float pulse = 0.5f + 0.5f * fastSinDeg(static_cast<float>(nowMs % 360u) * (360.0f / 360.0f));
        const float halfSpan = 32.0f + 22.0f * pulse;
        drawFastArc(spr, cx, cy, rOut, rIn, 180.0f - halfSpan, 2.0f * halfSpan, pal.warn, pal.bg, true);
    } else if (p.state == ReactionState::ChimeParked) {
        const float pulse = 0.5f + 0.5f * fastSinDeg(static_cast<float>(nowMs % 480u) * (360.0f / 480.0f));
        const uint16_t col = dimColor565(pal.accent, 0.55f + 0.45f * pulse);
        drawFastArc(spr, cx, cy, rOut, rIn, 65.0f, 50.0f, col, pal.bg, true);
        drawFastArc(spr, cx, cy, rOut, rIn, 245.0f, 50.0f, col, pal.bg, true);
    } else if (p.state == ReactionState::HardBrake || snap.lonG < -0.20f) {
        const float mag = clampf(std::max(intensity, -snap.lonG), 0.15f, 1.0f);
        const float halfSpan = 20.0f + 55.0f * mag;
        drawFastArc(spr, cx, cy, rOut, rIn, 180.0f - halfSpan, 2.0f * halfSpan, pal.alert, pal.bg, true);
    } else if (p.state == ReactionState::HardAccel || snap.lonG > 0.20f) {
        const float mag = clampf(std::max(intensity, snap.lonG), 0.15f, 1.0f);
        const float halfSpan = 20.0f + 55.0f * mag;
        drawFastArc(spr, cx, cy, rOut, rIn, 360.0f - halfSpan, 2.0f * halfSpan, pal.accent, pal.bg, true);
    } else if (p.state == ReactionState::HardCornerLeft || snap.latG < -0.20f) {
        const float mag = clampf(std::max(intensity, -snap.latG), 0.15f, 1.0f);
        const float halfSpan = 18.0f + 48.0f * mag;
        drawFastArc(spr, cx, cy, rOut, rIn, 90.0f - halfSpan, 2.0f * halfSpan, pal.warn, pal.bg, true);
    } else if (p.state == ReactionState::HardCornerRight || snap.latG > 0.20f) {
        const float mag = clampf(std::max(intensity, snap.latG), 0.15f, 1.0f);
        const float halfSpan = 18.0f + 48.0f * mag;
        drawFastArc(spr, cx, cy, rOut, rIn, 270.0f - halfSpan, 2.0f * halfSpan, pal.warn, pal.bg, true);
    } else if (p.state == ReactionState::Dancing) {
        if (p.danceVariant == 1u) {
            // Dance 2: Smooth swinging top pendulum arc
            const float swing = fastSinDeg(static_cast<float>(nowMs % 1500u) * (360.0f / 1500.0f)) * 58.0f;
            drawFastArc(spr, cx, cy, rOut, rIn, 180.0f + swing - 38.0f, 76.0f, pal.accent, pal.bg, true);
        } else if (p.danceVariant == 2u) {
            // Dance 3: Smooth fast dual-color strobe arcs
            const float rot = static_cast<float>(nowMs % 3200u) * (360.0f / 3200.0f);
            for (uint8_t seg = 0; seg < 4; ++seg) {
                const float s = rot + static_cast<float>(seg) * 90.0f;
                drawFastArc(spr, cx, cy, rOut, rIn, s, 42.0f, (seg & 1u) ? pal.warn : pal.accent, pal.bg, true);
            }
        } else {
            const float rot = static_cast<float>(nowMs % 6000u) * (360.0f / 6000.0f);
            const float span = 34.0f + 36.0f * intensity;
            for (uint8_t seg = 0; seg < 3; ++seg) {
                const float s = rot + static_cast<float>(seg) * 120.0f;
                drawFastArc(spr, cx, cy, rOut, rIn, s, span, pal.accent, pal.bg, true);
            }
        }
    } else if (p.state == ReactionState::HighSpeed) {
        drawFastArc(spr, cx, cy, rOut, rIn, 110.0f, 140.0f, pal.accent, pal.bg, true);
    } else {
        // Gentle ambient breathing aura at top
        const float halfSpan = 16.0f + 24.0f * intensity;
        drawFastArc(spr, cx, cy, rOut, rIn, 180.0f - halfSpan, 2.0f * halfSpan, pal.accent, pal.bg, true);
    }
}

void drawSpeedPill(DottieCanvas& spr, int16_t cx, int16_t cy, float scale,
                   const SensorSnapshot& snap, const DottieConfig& cfg, const ThemePalette& pal) {
    if (!snap.gpsFix && !snap.simActive) {
        return;
    }

    const bool useMph = (cfg.speedUnit == SpeedUnit::Mph);
    const float displaySpeed = useMph ? (snap.speedKmh * 0.621371f) : snap.speedKmh;
    const int speedInt = static_cast<int>(std::lround(std::max(0.0f, displaySpeed)));

    char buf[24];
    std::snprintf(buf, sizeof(buf), "%d %s", speedInt, useMph ? "MPH" : "KMH");

    const int16_t pillW = scMin1(88.0f, scale);
    const int16_t pillH = scMin1(24.0f, scale);
    const int16_t pillY = cy + sc(66.0f, scale);
    spr.fillSmoothRoundRect(cx - pillW / 2, pillY - pillH / 2, pillW, pillH, pillH / 2, pal.pillBg, pal.bg);

    const uint8_t textSize = (scale >= 1.35f) ? 2 : 1;
    spr.drawCenteredText(buf, cx, pillY + 1, 2, textSize, pal.text, pal.pillBg);
}

void renderCompanion(DottieCanvas& spr, int16_t cx, int16_t cy, int16_t r, float scale,
                     const PersonalityOutput& p, const SensorSnapshot& snap,
                     const DottieConfig& cfg, const ThemePalette& pal, uint32_t nowMs) {
    spr.fillSprite(pal.bg);
    const FaceStyle fallbackStyle = (cfg.faceStyle == FaceStyle::CustomGif) ? FaceStyle::Anime : cfg.faceStyle;
    drawDottieFace(spr, cx, cy, scale, p, pal, fallbackStyle, nowMs, true,
                   cfg.theme == ThemeId::Custom);

    drawCompanionHudRing(spr, cx, cy, r, scale, p, snap, pal, nowMs);
    drawSpeedPill(spr, cx, cy, scale, snap, cfg, pal);
}

void fillSpriteExceptRect(DottieCanvas& spr, int16_t rx, int16_t ry, int16_t rw, int16_t rh, uint16_t color) {
    const int16_t w = spr.width();
    const int16_t h = spr.height();
    const int16_t x0 = std::max<int16_t>(0, rx);
    const int16_t y0 = std::max<int16_t>(0, ry);
    const int16_t x1 = std::min<int16_t>(w, static_cast<int16_t>(rx + rw));
    const int16_t y1 = std::min<int16_t>(h, static_cast<int16_t>(ry + rh));
    if (x0 >= x1 || y0 >= y1) {
        spr.fillSprite(color);
        return;
    }
    if (y0 > 0) {
        spr.fillRect(0, 0, w, y0, color);
    }
    if (y1 < h) {
        spr.fillRect(0, y1, w, static_cast<int16_t>(h - y1), color);
    }
    if (x0 > 0) {
        spr.fillRect(0, y0, x0, static_cast<int16_t>(y1 - y0), color);
    }
    if (x1 < w) {
        spr.fillRect(x1, y0, static_cast<int16_t>(w - x1), static_cast<int16_t>(y1 - y0), color);
    }
}

void renderSpeedometer(DottieCanvas& spr, int16_t cx, int16_t cy, int16_t r, float scale,
                       const PersonalityOutput& p, const SensorSnapshot& snap,
                       const DottieConfig& cfg, const ThemePalette& pal, uint32_t nowMs,
                       bool drawProceduralFace = true) {
    // 270-degree arc: 45 deg (7:30) clockwise to 315 deg (4:30)
    constexpr uint32_t kStartDeg = 45u;
    constexpr uint32_t kEndDeg = 315u;
    constexpr float kArcSpanDeg = 270.0f;

    const int16_t rOut = r - scMin1(4.0f, scale);
    const int16_t rIn = r - scMin1(16.0f, scale);
    drawFastArc(spr, cx, cy, rOut, rIn, static_cast<float>(kStartDeg), kArcSpanDeg, pal.track, pal.bg, true);

    const bool useMph = (cfg.speedUnit == SpeedUnit::Mph);
    const float maxSpeed = useMph ? 140.0f : 220.0f;
    const float displaySpeed = std::max(0.0f, useMph ? (snap.speedKmh * 0.621371f) : snap.speedKmh);
    const float ratio = clampf(displaySpeed / maxSpeed, 0.0f, 1.0f);
    const float activeDeg = ratio * kArcSpanDeg;

    if (activeDeg > 0.5f) {
        const uint16_t arcColor = (snap.speedKmh >= cfg.highwayThresholdKmh) ? pal.warn : pal.accent;
        drawFastArc(spr, cx, cy, rOut, rIn, static_cast<float>(kStartDeg), activeDeg, arcColor, pal.bg, true);
    }

    // Graduated tick marks around the 270-degree dial
    const int16_t tickOuter = r - scMin1(19.0f, scale);
    const int16_t tickInnerMajor = r - scMin1(28.0f, scale);
    const int16_t tickInnerMinor = r - scMin1(24.0f, scale);
    for (int deg = 45; deg <= 315; deg += 15) {
        const bool major = ((deg - 45) % 45 == 0);
        // TFT_eSPI angle 0 is 6 o'clock (+Y), increasing clockwise (-X at 90)
        const float rad = static_cast<float>(deg) * kDegToRad;
        const float sinA = -std::sin(rad);
        const float cosA = std::cos(rad);
        const int16_t rInner = major ? tickInnerMajor : tickInnerMinor;
        const int16_t x0 = cx + static_cast<int16_t>(std::lround(sinA * tickOuter));
        const int16_t y0 = cy + static_cast<int16_t>(std::lround(cosA * tickOuter));
        const int16_t x1 = cx + static_cast<int16_t>(std::lround(sinA * rInner));
        const int16_t y1 = cy + static_cast<int16_t>(std::lround(cosA * rInner));
        spr.drawLine(x0, y0, x1, y1, major ? pal.text : pal.muted);
    }

    // Mini reactive Dottie face in upper-center dial
    if (drawProceduralFace && cfg.speedoShowFace) {
        const FaceStyle dialFaceStyle = (cfg.faceStyle == FaceStyle::CustomGif) ? FaceStyle::Anime : cfg.faceStyle;
        drawDottieFace(spr, cx, cy - sc(46.0f, scale), scale * 0.44f, p, pal, dialFaceStyle, nowMs, false,
                       cfg.theme == ThemeId::Custom);
    }

    // Large crisp digital speed readout
    char speedBuf[12];
    const int speedInt = static_cast<int>(std::lround(displaySpeed));
    std::snprintf(speedBuf, sizeof(speedBuf), "%d", speedInt);

    const uint8_t textSize = (scale >= 1.35f) ? 2 : 1;
    const int16_t speedY = cfg.speedoShowFace ? (cy + sc(10.0f, scale)) : (cy - sc(10.0f, scale));
    const int16_t unitY = cfg.speedoShowFace ? (cy + sc(38.0f, scale)) : (cy + sc(26.0f, scale));
    spr.drawCenteredText(speedBuf, cx, speedY, 6, textSize, pal.text, pal.bg);
    spr.drawCenteredText(useMph ? "MPH" : "KM/H", cx, unitY, 2, textSize, pal.muted, pal.bg);

    // Live G-force horizontal bar at bottom
    const int16_t barW = scMin1(96.0f, scale);
    const int16_t barH = scMin1(8.0f, scale);
    const int16_t barY = cfg.speedoShowFace ? (cy + sc(58.0f, scale)) : (cy + sc(50.0f, scale));
    spr.fillSmoothRoundRect(cx - barW / 2, barY - barH / 2, barW, barH, barH / 2, pal.track, pal.bg);

    const float gNorm = clampf(snap.latG / 1.0f, -1.0f, 1.0f);
    const int16_t dotR = scMin1(5.0f, scale);
    const int16_t dotX = cx + static_cast<int16_t>(std::lround(gNorm * static_cast<float>(barW / 2 - dotR)));
    const uint16_t dotCol = (snap.lonG < -0.25f) ? pal.alert : pal.accent;
    spr.fillSmoothCircle(dotX, barY, dotR, dotCol, pal.bg);

    // GPS fix / Sim indicator icon at bottom-center
    const uint8_t iconScale = std::max<uint8_t>(1, static_cast<uint8_t>(std::lround(scale)));
    const int16_t iconW = static_cast<int16_t>(PixelIcons::kIconWidth * iconScale);
    const int16_t iconY = cfg.speedoShowFace ? (cy + sc(74.0f, scale)) : (cy + sc(68.0f, scale));
    if (snap.simActive) {
        spr.drawCenteredText("SIM", cx, iconY + sc(6.0f, scale), 2, textSize, pal.warn, pal.bg);
    } else {
        const uint16_t gpsCol = snap.gpsFix ? pal.accent : pal.muted;
        PixelIcons::drawIcon1Bit(spr, cx - iconW / 2, iconY, PixelIcons::kIconGpsSat,
                                 PixelIcons::kIconWidth, PixelIcons::kIconHeight, gpsCol, iconScale);
    }
}

}  // namespace

void Renderer::drawBootSplash(DottieCanvas& spr, float progress, const DottieConfig& cfg) {
    const int16_t w = spr.width();
    const int16_t h = spr.height();
    const int16_t cx = w / 2;
    const int16_t cy = h / 2;
    const int16_t r = (w < h ? w : h) / 2;
    const float scale = static_cast<float>(w) / 240.0f;

    const float clamped = clampf(progress, 0.0f, 1.0f);
    const ThemePalette pal = paletteFor(cfg, false);

    spr.fillSprite(pal.bg);

    const int16_t rOut = r - scMin1(4.0f, scale);
    const int16_t rIn = r - scMin1(11.0f, scale);
    spr.drawSmoothArc(cx, cy, rOut, rIn, 45u, 315u, pal.track, pal.bg, true);

    const uint32_t sweep = static_cast<uint32_t>(std::lround(clamped * 270.0f));
    if (sweep > 0u) {
        spr.drawSmoothArc(cx, cy, rOut, rIn, 45u, 45u + sweep, pal.accent, pal.bg, true);
    }

    // Opening cute eyes as boot progresses
    const float lidTop = clampf(1.0f - clamped * 1.15f, 0.0f, 0.95f);
    const int16_t eyeSpread = sc(28.0f, scale);
    const int16_t ew = scMin1(26.0f, scale);
    const int16_t eh = scMin1(30.0f, scale);
    const int16_t eyeY = cy - sc(12.0f, scale);

    drawEye(spr, cx - eyeSpread, eyeY, ew, eh, scMin1(9.0f, scale),
            lidTop, 0.12f, 0.0f, true, pal.eye, pal.bg, scale);
    drawEye(spr, cx + eyeSpread, eyeY, ew, eh, scMin1(9.0f, scale),
            lidTop, 0.12f, 0.0f, false, pal.eye, pal.bg, scale);

    spr.drawCenteredText("DOTTIE", cx, cy + sc(38.0f, scale), 4, (scale >= 1.35f) ? 2 : 1, pal.text, pal.bg);
    hudCacheValid_ = false;
    lastGifSpeedPill_ = false;
    lastFrameWasGif_ = false;
    lastFrameWasMiniGif_ = false;
}

void Renderer::drawTransferOverlay(DottieCanvas& spr, const char* title, int progressPct,
                                   const char* subtitle, const DottieConfig& cfg) {
    const int16_t w = spr.width();
    const int16_t h = spr.height();
    const int16_t cx = w / 2;
    const int16_t cy = h / 2;
    const int16_t r = (w < h ? w : h) / 2;
    const float scale = static_cast<float>(w) / 240.0f;

    const ThemePalette pal = paletteFor(cfg, false);
    spr.fillSprite(pal.bg);

    const int16_t rOut = r - scMin1(4.0f, scale);
    const int16_t rIn = r - scMin1(11.0f, scale);
    drawFullRingTrack(spr, cx, cy, rOut, rIn, pal.track, pal.bg);

    if (progressPct >= 0) {
        const int clamped = std::max(0, std::min(100, progressPct));
        const uint32_t sweep = static_cast<uint32_t>(std::lround((static_cast<float>(clamped) / 100.0f) * 359.0f));
        if (sweep > 0u) {
            spr.drawSmoothArc(cx, cy, rOut, rIn, 0u, sweep, pal.accent, pal.bg, true);
        }
    } else {
        const uint32_t rot = (millis() / 8u) % 360u;
        spr.drawSmoothArc(cx, cy, rOut, rIn, rot, (rot + 90u) % 360u, pal.accent, pal.bg, true);
    }

    const uint8_t fontScale = (scale >= 1.35f) ? 2 : 1;
    spr.drawCenteredText((title != nullptr) ? title : "UPDATING", cx, cy - sc(28.0f, scale), 4, fontScale, pal.text, pal.bg);

    const int16_t barW = sc(140.0f, scale);
    const int16_t barH = scMin1(14.0f, scale);
    const int16_t barX = cx - barW / 2;
    const int16_t barY = cy + sc(4.0f, scale) - barH / 2;
    const int16_t barR = barH / 2;
    spr.fillSmoothRoundRect(barX, barY, barW, barH, barR, pal.track, pal.bg);

    if (progressPct >= 0) {
        const int clamped = std::max(0, std::min(100, progressPct));
        const int16_t fillW = static_cast<int16_t>((static_cast<int32_t>(barW) * clamped) / 100);
        if (fillW >= barH) {
            spr.fillSmoothRoundRect(barX, barY, fillW, barH, barR, pal.accent, pal.track);
        } else if (fillW > 0) {
            spr.fillSmoothRoundRect(barX, barY, barH, barH, barR, pal.accent, pal.track);
        }
    } else {
        const int16_t segW = std::max<int16_t>(barH, (barW * 35) / 100);
        const int16_t travel = barW - segW;
        const float phase = static_cast<float>((millis() % 1200u)) / 1200.0f;
        const float tri = (phase < 0.5f) ? (phase * 2.0f) : (2.0f - phase * 2.0f);
        const int16_t segX = barX + static_cast<int16_t>(std::lround(tri * static_cast<float>(travel)));
        spr.fillSmoothRoundRect(segX, barY, segW, barH, barR, pal.accent, pal.track);
    }

    if (subtitle != nullptr && subtitle[0] != '\0') {
        spr.drawCenteredText(subtitle, cx, cy + sc(32.0f, scale), 2, fontScale, pal.muted, pal.bg);
    }

    hudCacheValid_ = false;
    lastGifSpeedPill_ = false;
    lastFrameWasGif_ = false;
    lastFrameWasMiniGif_ = false;
}

void Renderer::invalidateCache() {
    hudCacheValid_ = false;
    lastGifSpeedPill_ = false;
    lastFrameWasGif_ = false;
    lastFrameWasMiniGif_ = false;
}

namespace {

uint32_t fnvHash(uint32_t h, uint32_t val) {
    h ^= val;
    h *= 16777619u;
    return h;
}

uint32_t computeLayoutSignature(const PersonalityOutput& p, const SensorSnapshot& snap,
                                const ObdSnapshot& obd, const DottieConfig& cfg, bool isNight,
                                const VisualOverlayState* overlay) {
    uint32_t h = 2166136261u;
    h = fnvHash(h, static_cast<uint32_t>(cfg.mode));
    h = fnvHash(h, static_cast<uint32_t>(cfg.theme));
    h = fnvHash(h, cfg.customAccentRgb);
    h = fnvHash(h, cfg.customEyeRgb);
    h = fnvHash(h, isNight ? 1u : 0u);
    h = fnvHash(h, static_cast<uint32_t>(cfg.faceStyle));
    h = fnvHash(h, static_cast<uint32_t>(cfg.speedUnit));
    h = fnvHash(h, snap.gpsFix ? 1u : 0u);
    h = fnvHash(h, snap.simActive ? 1u : 0u);

    const bool useMph = (cfg.speedUnit == SpeedUnit::Mph);
    const float displaySpeed = std::max(0.0f, useMph ? (snap.speedKmh * 0.621371f) : snap.speedKmh);
    h = fnvHash(h, static_cast<uint32_t>(std::lround(displaySpeed)));

    h = fnvHash(h, obd.linkAlive ? 1u : 0u);
    h = fnvHash(h, (std::strcmp(obd.elmState, "ready") == 0) ? 1u : 0u);
    h = fnvHash(h, static_cast<uint32_t>(cfg.wantedPid));
    h = fnvHash(h, static_cast<uint32_t>(obd.wantedPid));
    h = fnvHash(h, obd.wantedValid ? 1u : 0u);
    h = fnvHash(h, static_cast<uint32_t>(std::lround(clampf(obd.wantedValSi, -1000.0f, 20000.0f) * 10.0f)));
    h = fnvHash(h, static_cast<uint32_t>(obd.dtcCount));
    h = fnvHash(h, obd.dtcSeq);
    if (overlay != nullptr) {
        h = fnvHash(h, overlay->dtcPopupActive ? 1u : 0u);
        h = fnvHash(h, static_cast<uint32_t>(overlay->dtcPageIndex));
        h = fnvHash(h, (overlay->toastTitle != nullptr) ? 1u : 0u);
    }
    return h;
}

void drawDtcBadge(DottieCanvas& spr, int16_t cx, int16_t y, float scale, uint8_t dtcCount, const ThemePalette& pal) {
    if (dtcCount == 0u) return;
    const int16_t w = scMin1(76.0f, scale);
    const int16_t h = scMin1(20.0f, scale);
    spr.fillSmoothRoundRect(cx - w / 2, y - h / 2, w, h, h / 2, pal.alert, pal.bg);
    char label[20];
    std::snprintf(label, sizeof(label), "! %u DTC", static_cast<unsigned>(dtcCount));
    const uint8_t fs = (scale >= 1.35f) ? 2 : 1;
    spr.drawCenteredText(label, cx, y, 2, fs, pal.text, pal.alert);
}

void drawWrappedText(DottieCanvas& spr, const char* text, int16_t cx, int16_t startY, int16_t lineStep,
                     size_t maxCharsPerLine, uint8_t maxLines, uint8_t font, uint8_t fontScale,
                     uint16_t fg, uint16_t bg) {
    if (text == nullptr || text[0] == '\0' || maxCharsPerLine == 0 || maxLines == 0) return;
    size_t pos = 0;
    const size_t total = std::strlen(text);
    for (uint8_t line = 0; line < maxLines && pos < total; ++line) {
        while (pos < total && text[pos] == ' ') ++pos;
        if (pos >= total) break;
        size_t end = std::min(total, pos + maxCharsPerLine);
        if (end < total && text[end] != ' ') {
            size_t back = end;
            while (back > pos && text[back] != ' ') --back;
            if (back > pos) end = back;
        }
        char buf[64]{};
        const size_t n = std::min<size_t>(end - pos, sizeof(buf) - 1);
        std::memcpy(buf, text + pos, n);
        buf[n] = '\0';
        spr.drawCenteredText(buf, cx, static_cast<int16_t>(startY + static_cast<int16_t>(line) * lineStep),
                             font, fontScale, fg, bg);
        pos = end;
    }
}

void renderWantedPidScreen(DottieCanvas& spr, const DisplayGeometry& geom, float scale,
                           const ObdSnapshot& obd, const DottieConfig& cfg, const ThemePalette& pal) {
    const int16_t cx = geom.width / 2;
    const int16_t cy = geom.height / 2;
    const int16_t r = (geom.width < geom.height ? geom.width : geom.height) / 2;
    const uint8_t fs = (scale >= 1.35f) ? 2 : 1;

    spr.fillSprite(pal.bg);
    const int16_t rOut = r - scMin1(4.0f, scale);
    const int16_t rIn = r - scMin1(14.0f, scale);
    spr.drawSmoothArc(cx, cy, rOut, rIn, 45u, 315u, pal.track, pal.bg, true);

    const PidMeta* meta = PidCatalog::findById(cfg.wantedPid);
    const char* title = (meta != nullptr) ? meta->shortName : "PID";
    spr.drawCenteredText(title, cx, cy - sc(56.0f, scale), 4, fs, pal.muted, pal.bg);

    const bool imperial = (cfg.speedUnit == SpeedUnit::Mph);
    const bool pidMatches = (obd.wantedPid == cfg.wantedPid);
    if (!obd.linkAlive) {
        spr.drawCenteredText("OBD LINK", cx, cy - sc(6.0f, scale), 4, fs, pal.warn, pal.bg);
        spr.drawCenteredText("DISCONNECTED", cx, cy + sc(18.0f, scale), 2, fs, pal.muted, pal.bg);
    } else if (!obd.wantedValid || !pidMatches || meta == nullptr) {
        const char* statusMsg = (std::strcmp(obd.elmState, "ready") == 0) ? "UNSUPPORTED" : "CONNECTING...";
        spr.drawCenteredText(statusMsg, cx, cy, 4, fs, pal.warn, pal.bg);
    } else {
        const float dispVal = PidCatalog::toDisplayValue(meta->id, obd.wantedValSi, imperial);
        const char* unit = PidCatalog::unitLabel(meta->id, imperial);
        const float span = std::max(0.001f, meta->maxVal - meta->minVal);
        const float norm = clampf((obd.wantedValSi - meta->minVal) / span, 0.0f, 1.0f);
        const uint32_t sweep = static_cast<uint32_t>(std::lround(norm * 270.0f));
        const bool isWarn = meta->warnLow ? (obd.wantedValSi <= meta->warnVal) : (obd.wantedValSi >= meta->warnVal);
        const uint16_t arcColor = isWarn ? pal.alert : pal.accent;
        if (sweep > 0u) {
            spr.drawSmoothArc(cx, cy, rOut, rIn, 45u, 45u + sweep, arcColor, pal.bg, true);
        }

        char valBuf[20];
        if (meta->decimals == 0) {
            std::snprintf(valBuf, sizeof(valBuf), "%.0f", dispVal);
        } else {
            std::snprintf(valBuf, sizeof(valBuf), "%.1f", dispVal);
        }
        spr.drawCenteredText(valBuf, cx, cy - sc(4.0f, scale), 6, fs, pal.text, pal.bg);
        spr.drawCenteredText(unit, cx, cy + sc(32.0f, scale), 4, fs, pal.accent, pal.bg);
    }

    if (obd.dtcCount > 0u) {
        drawDtcBadge(spr, cx, cy + sc(66.0f, scale), scale, obd.dtcCount, pal);
    } else {
        const uint16_t dotCol = obd.linkAlive ? ((std::strcmp(obd.elmState, "ready") == 0) ? 0x07E0u : pal.warn) : pal.alert;
        spr.fillSmoothCircle(cx, cy + sc(70.0f, scale), scMin1(5.0f, scale), dotCol, pal.bg);
    }
}

void renderDtcScreen(DottieCanvas& spr, const DisplayGeometry& geom, float scale,
                     const ObdSnapshot& obd, uint8_t pageIdx, const ThemePalette& pal) {
    const int16_t cx = geom.width / 2;
    const int16_t cy = geom.height / 2;
    const int16_t r = (geom.width < geom.height ? geom.width : geom.height) / 2;
    const uint8_t fs = (scale >= 1.35f) ? 2 : 1;

    spr.fillSprite(pal.bg);
    const int16_t rOut = r - scMin1(4.0f, scale);
    const int16_t rIn = r - scMin1(10.0f, scale);

    if (obd.dtcCount == 0u) {
        drawFullRingTrack(spr, cx, cy, rOut, rIn, 0x07E0u, pal.bg);
        spr.drawCenteredText("ALL CLEAR", cx, cy - sc(10.0f, scale), 4, fs, 0x07E0u, pal.bg);
        spr.drawCenteredText("NO FAULTS", cx, cy + sc(20.0f, scale), 2, fs, pal.muted, pal.bg);
        return;
    }

    const uint8_t idx = pageIdx % obd.dtcCount;
    const ObdDtcEntry& dtc = obd.dtcs[idx];
    const bool isConfirmed = (dtc.status != 'P');
    const uint16_t sevCol = isConfirmed ? pal.alert : pal.warn;
    drawFullRingTrack(spr, cx, cy, rOut, rIn, sevCol, pal.bg);

    const int16_t pillW = scMin1(104.0f, scale);
    const int16_t pillH = scMin1(22.0f, scale);
    spr.fillSmoothRoundRect(cx - pillW / 2, cy - sc(64.0f, scale) - pillH / 2, pillW, pillH, pillH / 2, sevCol, pal.bg);
    spr.drawCenteredText(isConfirmed ? "CONFIRMED" : "PENDING", cx, cy - sc(64.0f, scale), 2, fs,
                         isConfirmed ? pal.text : pal.bg, sevCol);

    spr.drawCenteredText(dtc.code, cx, cy - sc(28.0f, scale), 4, fs, pal.text, pal.bg);
    drawWrappedText(spr, dtc.desc, cx, cy + sc(6.0f, scale), scMin1(18.0f, scale),
                    24u, 3u, 2, fs, pal.text, pal.bg);

    char pageBuf[16];
    std::snprintf(pageBuf, sizeof(pageBuf), "%u / %u", static_cast<unsigned>(idx + 1u),
                  static_cast<unsigned>(obd.dtcCount));
    spr.drawCenteredText(pageBuf, cx, cy + sc(74.0f, scale), 2, fs, pal.muted, pal.bg);
}

void renderToastScreen(DottieCanvas& spr, const DisplayGeometry& geom, float scale,
                       const VisualOverlayState& ov, const ThemePalette& pal) {
    const int16_t cx = geom.width / 2;
    const int16_t cy = geom.height / 2;
    const int16_t r = (geom.width < geom.height ? geom.width : geom.height) / 2;
    const uint8_t fs = (scale >= 1.35f) ? 2 : 1;
    const uint16_t ringCol = ov.toastError ? pal.alert : pal.accent;

    spr.fillSprite(pal.bg);
    drawFullRingTrack(spr, cx, cy, r - scMin1(4.0f, scale), r - scMin1(10.0f, scale), ringCol, pal.bg);
    spr.drawCenteredText(ov.toastTitle ? ov.toastTitle : "", cx, cy - sc(10.0f, scale), 4, fs, pal.text, pal.bg);
    if (ov.toastDetail != nullptr && ov.toastDetail[0] != '\0') {
        spr.drawCenteredText(ov.toastDetail, cx, cy + sc(22.0f, scale), 2, fs, pal.muted, pal.bg);
    }
}

uint32_t computeRingSignature(const PersonalityOutput& p, const SensorSnapshot& snap) {
    uint32_t h = 2166136261u;
    h = fnvHash(h, static_cast<uint32_t>(p.state));
    h = fnvHash(h, static_cast<uint32_t>(p.danceVariant));
    h = fnvHash(h, static_cast<uint32_t>(std::lround(clampf(p.pose.hudIntensity, 0.0f, 1.0f) * 20.0f)));
    h = fnvHash(h, static_cast<uint32_t>(std::lround(clampf(snap.lonG, -1.0f, 1.0f) * 20.0f)));
    h = fnvHash(h, static_cast<uint32_t>(std::lround(clampf(snap.latG, -1.0f, 1.0f) * 20.0f)));
    return h;
}

}  // namespace

DirtyRect Renderer::renderFrame(DottieCanvas& spr, const PersonalityOutput& p, const SensorSnapshot& snap,
                                const DottieConfig& cfg, bool isNight, uint32_t nowMs,
                                GifPlayer* gifPlayer) {
    return renderFrame(spr, p, snap, ObdSnapshot{}, cfg, isNight, nowMs, gifPlayer, nullptr);
}

DirtyRect Renderer::renderFrame(DottieCanvas& spr, const PersonalityOutput& p, const SensorSnapshot& snap,
                                const ObdSnapshot& obd, const DottieConfig& cfg, bool isNight, uint32_t nowMs,
                                GifPlayer* gifPlayer, const VisualOverlayState* overlay) {
    const DisplayGeometry geom = DisplayGeometry::fromCanvas(spr);
    const int16_t w = geom.width;
    const int16_t h = geom.height;
    const int16_t cx = w / 2;
    const int16_t cy = h / 2;
    const int16_t r = (w < h ? w : h) / 2;
    const float scale = static_cast<float>(w) / 240.0f;

    const ThemePalette pal = paletteFor(cfg, isNight);
    if (overlay != nullptr && overlay->toastTitle != nullptr) {
        renderToastScreen(spr, geom, scale, *overlay, pal);
        hudCacheValid_ = false;
        return {0, 0, w, h, true, false, false, 0, 0};
    }

    if ((overlay != nullptr && overlay->dtcPopupActive) || cfg.mode == DisplayMode::DtcViewer) {
        const uint32_t layoutSig = computeLayoutSignature(p, snap, obd, cfg, isNight, overlay);
        if (hudCacheValid_ && layoutSig == lastLayoutSig_ && !lastFrameWasGif_ && !lastFrameWasMiniGif_) {
            return {0, 0, 0, 0, false, true, false, 0, 0};
        }
        const uint8_t pageIdx = (overlay != nullptr) ? overlay->dtcPageIndex : 0u;
        renderDtcScreen(spr, geom, scale, obd, pageIdx, pal);
        hudCacheValid_ = true;
        lastLayoutSig_ = layoutSig;
        lastFrameWasGif_ = false;
        lastFrameWasMiniGif_ = false;
        return {0, 0, w, h, true, false, false, 0, 0};
    }

    const uint32_t layoutSig = computeLayoutSignature(p, snap, obd, cfg, isNight, overlay);
    const uint32_t ringSig = computeRingSignature(p, snap);
    const int16_t ringIn = r - scMin1(10.0f, scale);

    const bool animatedRing = (cfg.mode == DisplayMode::Companion) &&
                              (p.state == ReactionState::Dancing ||
                               p.state == ReactionState::Scared ||
                               p.state == ReactionState::ChimeDriving ||
                               p.state == ReactionState::ChimeParked);

    if (cfg.mode == DisplayMode::Companion && cfg.faceStyle == FaceStyle::CustomGif && gifPlayer != nullptr) {
        bool gifFrameDrawn = false;
        const bool gifRendered = gifPlayer->renderToSprite(
            spr, GifSlot::primarySlotFor(p.state, p.mood, p.danceVariant), pal.bg, nowMs, cfg.gifPack, &gifFrameDrawn);
        if (gifRendered) {
            const bool layoutChanged = !hudCacheValid_ || (layoutSig != lastLayoutSig_) || !lastFrameWasGif_;
            const bool ringChanged = layoutChanged || (ringSig != lastRingSig_) || animatedRing;
            if (!gifFrameDrawn && !layoutChanged && !ringChanged) {
                return {0, 0, 0, 0, false, true, false, 0, 0};
            }
            if (!gifFrameDrawn && !layoutChanged && ringChanged) {
                drawCompanionHudRing(spr, cx, cy, r, scale, p, snap, pal, nowMs);
                lastRingSig_ = ringSig;
                return {0, 0, 0, 0, false, false, true, static_cast<int16_t>(std::max<int16_t>(0, ringIn - 2)), r};
            }
            const bool pillVisible = (snap.gpsFix || snap.simActive);
            if (!pillVisible && lastGifSpeedPill_) {
                const int16_t pillW = scMin1(88.0f, scale);
                const int16_t pillH = scMin1(24.0f, scale);
                const int16_t pillY = cy + sc(66.0f, scale);
                spr.fillRect(cx - pillW / 2 - 1, pillY - pillH / 2 - 1, pillW + 2, pillH + 2, pal.bg);
            }
            drawCompanionHudRing(spr, cx, cy, r, scale, p, snap, pal, nowMs);
            drawSpeedPill(spr, cx, cy, scale, snap, cfg, pal);
            lastGifSpeedPill_ = pillVisible;
            lastFrameWasGif_ = true;
            lastFrameWasMiniGif_ = false;
            hudCacheValid_ = true;
            lastLayoutSig_ = layoutSig;
            lastRingSig_ = ringSig;
            return {0, 0, w, h, true, false, false, 0, 0};
        }
    }
    lastGifSpeedPill_ = false;

    const bool needFull = !hudCacheValid_ || (layoutSig != lastLayoutSig_) || lastFrameWasGif_ || lastFrameWasMiniGif_;
    const bool ringDirty = (ringSig != lastRingSig_) || animatedRing;
    lastFrameWasGif_ = false;
    lastFrameWasMiniGif_ = false;

    if (cfg.mode == DisplayMode::WantedPid) {
        if (!needFull) {
            return {0, 0, 0, 0, false, true, false, 0, 0};
        }
        renderWantedPidScreen(spr, geom, scale, obd, cfg, pal);
        hudCacheValid_ = true;
        lastLayoutSig_ = layoutSig;
        lastRingSig_ = ringSig;
        return {0, 0, w, h, true, false, false, 0, 0};
    }

    if (!needFull) {
        {
            const int16_t rx = sc(40.0f, scale);
            const int16_t ry = sc(50.0f, scale);
            const int16_t rw = sc(160.0f, scale);
            const int16_t rh = sc(123.0f, scale);
            spr.fillRect(rx, ry, rw, rh, pal.bg);
            const FaceStyle fallbackStyle = (cfg.faceStyle == FaceStyle::CustomGif) ? FaceStyle::Anime : cfg.faceStyle;
            drawDottieFace(spr, cx, cy, scale, p, pal, fallbackStyle, nowMs, true,
                           cfg.theme == ThemeId::Custom);
            if (ringDirty) {
                drawCompanionHudRing(spr, cx, cy, r, scale, p, snap, pal, nowMs);
                lastRingSig_ = ringSig;
            }
            return {rx, ry, rw, rh, false, false, ringDirty,
                    ringDirty ? static_cast<int16_t>(std::max<int16_t>(0, ringIn - 2)) : static_cast<int16_t>(0),
                    ringDirty ? r : static_cast<int16_t>(0)};
        }
    }

    if (cfg.mode == DisplayMode::WantedPid) {
        renderWantedPidScreen(spr, geom, scale, obd, cfg, pal);
    } else {
        renderCompanion(spr, cx, cy, r, scale, p, snap, cfg, pal, nowMs);
        if (obd.dtcCount > 0u) {
            drawDtcBadge(spr, cx, cy + sc(66.0f, scale), scale, obd.dtcCount, pal);
        }
    }

    hudCacheValid_ = true;
    lastLayoutSig_ = layoutSig;
    lastRingSig_ = ringSig;
    return {0, 0, w, h, true, false, false, 0, 0};
}
