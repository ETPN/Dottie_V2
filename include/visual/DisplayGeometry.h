#pragma once

#include <cstdint>

#include "DottieCanvas.h"

struct DisplayGeometry {
    int16_t width = 240;
    int16_t height = 240;
    bool isRound = true;
    int16_t safeMarginPx = 14;

    static DisplayGeometry fromCanvas(const DottieCanvas& c) {
        const int16_t w = c.width();
        const int16_t h = c.height();
        const int16_t minDim = (w < h) ? w : h;
        const bool round = (w == h);
        const int16_t margin = static_cast<int16_t>((minDim * 14) / 240);
        DisplayGeometry g;
        g.width = w;
        g.height = h;
        g.isRound = round;
        g.safeMarginPx = margin;
        return g;
    }
};
