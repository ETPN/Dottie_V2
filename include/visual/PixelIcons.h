#pragma once

#ifndef DOTTIE_NATIVE_TEST
#include <Arduino.h>
#else
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*(const uint8_t*)(addr))
#endif
#endif
#include <cstdint>

#include "DottieCanvas.h"

namespace PixelIcons {

constexpr uint8_t kIconWidth = 16;
constexpr uint8_t kIconHeight = 16;

// 16x16 Music Note (eighth-note pair)
static const uint8_t kIconMusicNote[32] PROGMEM = {
    0x00, 0x00,
    0x01, 0xFC,
    0x01, 0xFC,
    0x01, 0x84,
    0x01, 0x84,
    0x01, 0x84,
    0x01, 0x84,
    0x01, 0x84,
    0x01, 0x84,
    0x01, 0x9C,
    0x0F, 0xBC,
    0x1F, 0xBC,
    0x1F, 0x98,
    0x0F, 0x00,
    0x00, 0x00,
    0x00, 0x00
};

// 16x16 Flame / Boost
static const uint8_t kIconFlame[32] PROGMEM = {
    0x00, 0x00,
    0x01, 0x80,
    0x03, 0x80,
    0x03, 0xC0,
    0x07, 0xC0,
    0x0F, 0xE0,
    0x0E, 0x70,
    0x1C, 0x70,
    0x1C, 0x38,
    0x38, 0x38,
    0x38, 0x38,
    0x3C, 0x78,
    0x1E, 0xF0,
    0x0F, 0xE0,
    0x07, 0xC0,
    0x00, 0x00
};

// 16x16 Zzz
static const uint8_t kIconZzz[32] PROGMEM = {
    0x00, 0x00,
    0x00, 0x7E,
    0x00, 0x0C,
    0x00, 0x18,
    0x00, 0x30,
    0x00, 0x7E,
    0x07, 0xC0,
    0x00, 0xC0,
    0x01, 0x80,
    0x03, 0x00,
    0x07, 0xC0,
    0x78, 0x00,
    0x18, 0x00,
    0x30, 0x00,
    0x78, 0x00,
    0x00, 0x00
};

// 16x16 Sweat Drop
static const uint8_t kIconSweatDrop[32] PROGMEM = {
    0x00, 0x00,
    0x01, 0x80,
    0x01, 0x80,
    0x03, 0xC0,
    0x03, 0xC0,
    0x07, 0xE0,
    0x0F, 0xF0,
    0x0F, 0xB0,
    0x1F, 0x38,
    0x1E, 0x38,
    0x1E, 0x78,
    0x1F, 0xF8,
    0x0F, 0xF0,
    0x07, 0xE0,
    0x03, 0xC0,
    0x00, 0x00
};

// 16x16 GPS Satellite
static const uint8_t kIconGpsSat[32] PROGMEM = {
    0x00, 0x00,
    0x0E, 0x00,
    0x1F, 0x00,
    0x1B, 0x00,
    0x0E, 0x00,
    0x04, 0x60,
    0x03, 0xE0,
    0x07, 0xC0,
    0x07, 0xC0,
    0x03, 0xE0,
    0x06, 0x40,
    0x00, 0x70,
    0x00, 0xD8,
    0x00, 0xF8,
    0x00, 0x70,
    0x00, 0x00
};

inline void drawIcon1Bit(DottieCanvas& spr, int16_t x, int16_t y, const uint8_t* bmp,
                         uint8_t w, uint8_t h, uint16_t color, uint8_t scale = 1) {
    if (bmp == nullptr || w == 0 || h == 0 || scale == 0) {
        return;
    }
    const uint8_t bytesPerRow = static_cast<uint8_t>((w + 7u) / 8u);
    for (uint8_t row = 0; row < h; ++row) {
        const int16_t py = y + static_cast<int16_t>(row) * static_cast<int16_t>(scale);
        uint8_t col = 0;
        while (col < w) {
            const uint8_t byteVal = pgm_read_byte(bmp + row * bytesPerRow + (col >> 3));
            if (!(byteVal & (0x80u >> (col & 7u)))) {
                ++col;
                continue;
            }
            const uint8_t runStart = col;
            ++col;
            while (col < w) {
                const uint8_t b = pgm_read_byte(bmp + row * bytesPerRow + (col >> 3));
                if (!(b & (0x80u >> (col & 7u)))) {
                    break;
                }
                ++col;
            }
            const int16_t px = x + static_cast<int16_t>(runStart) * static_cast<int16_t>(scale);
            const int16_t runW = static_cast<int16_t>(col - runStart) * static_cast<int16_t>(scale);
            if (scale == 1 && runW == 1) {
                spr.drawPixel(px, py, color);
            } else {
                spr.fillRect(px, py, runW, scale, color);
            }
        }
    }
}

}  // namespace PixelIcons
