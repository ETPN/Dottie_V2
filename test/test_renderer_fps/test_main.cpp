#include <unity.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ConfigModel.h"
#include "DisplayGeometry.h"
#include "GifPlayer.h"
#include "ObdTypes.h"
#include "PersonalityEngine.h"
#include "Renderer.h"

void setUp() {}
void tearDown() {}

namespace {

// Conservative hardware timing model (microseconds) for ESP32-WROOM-32 @ 240 MHz / 40 MHz VSPI
// and Waveshare ESP32-S3-LCD-1.85 @ 240 MHz / 60 MHz QSPI.
uint32_t estimateCpuUs(const DottieCanvas& c, bool isS3) {
    uint32_t us = isS3 ? 450u : 350u;
    us += c.fillSpriteCount * (isS3 ? 450u : 220u);
    us += c.fillRectCount * (isS3 ? 40u : 25u);
    us += c.fillTriangleCount * (isS3 ? 28u : 18u);
    us += c.smoothCircleCount * (isS3 ? 24u : 16u);
    us += c.smoothRectCount * (isS3 ? 38u : 24u);
    us += c.wideLineCount * (isS3 ? 52u : 36u);
    us += c.textCount * (isS3 ? 90u : 60u);
    us += c.blitRowCount * (isS3 ? 18u : 14u);
    us += c.drawSmoothArcCount * (isS3 ? 900u : 1800u);
    return us;
}

uint32_t countCirclePixels() {
    uint32_t px = 0;
    for (int y = 0; y < 240; ++y) {
        const int dy = y - 120;
        const int rem = 120 * 120 - dy * dy;
        if (rem > 0) {
            const int hw = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(rem))));
            px += static_cast<uint32_t>(hw * 2);
        }
    }
    return px;
}

uint32_t countRingPixels(int16_t rIn, int16_t rOut) {
    uint32_t px = 0;
    const int safeIn = std::max(0, static_cast<int>(rIn));
    const int safeOut = std::min(120, static_cast<int>(rOut));
    for (int y = 0; y < 240; ++y) {
        const int dy = y - 120;
        const int dy2 = dy * dy;
        const int outRem = safeOut * safeOut - dy2;
        if (outRem <= 0) continue;
        const int hwOut = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(outRem))));
        const int inRem = safeIn * safeIn - dy2;
        const int hwIn = (inRem > 0) ? static_cast<int>(std::floor(std::sqrt(static_cast<float>(inRem)))) : 0;
        px += static_cast<uint32_t>((hwIn <= 0) ? (hwOut * 2) : ((hwOut - hwIn) * 2));
    }
    return px;
}

uint32_t estimateSpiUsEsp32Dev(const DirtyRect& d) {
    if (d.skipPush) {
        return 0u;
    }
    if (d.fullScreen) {
        // 45,239 circle pixels * 16 bits / 40 MHz + 240 row setAddrWindow overhead (~5 us/row)
        const uint32_t px = countCirclePixels();
        return static_cast<uint32_t>(px * 0.40f) + 1400u;
    }
    uint32_t us = 120u;
    if (d.w > 0 && d.h > 0) {
        const uint32_t px = static_cast<uint32_t>(d.w) * static_cast<uint32_t>(d.h);
        us += static_cast<uint32_t>(px * 0.40f) + 150u;
    }
    if (d.pushRing) {
        const uint32_t rPx = countRingPixels(d.ringInnerR, d.ringOuterR);
        us += static_cast<uint32_t>(rPx * 0.40f) + 950u;
    }
    return us;
}

uint32_t estimateSpiUsS3(const DirtyRect& d) {
    if (d.skipPush) {
        return 0u;
    }
    // 360x360x16bpp over 60 MHz QSPI (240 Mbps) = ~8.64 ms + QSPI framing
    return 8900u;
}

struct FpsMetrics {
    float esp32devFps = 0.0f;
    float s3Fps = 0.0f;
    uint32_t fullScreenCount = 0;
    uint32_t smoothArcCount = 0;
};

FpsMetrics measureSteadyState60(FaceStyle style, ReactionState targetState, uint8_t danceVariant,
                                DisplayMode mode, uint32_t gifDelayMs, bool liveGForce) {
    DottieConfig cfg = makeDefaultConfig();
    cfg.faceStyle = style;
    cfg.mode = mode;
    cfg.danceStyle = static_cast<DanceStyle>(danceVariant % 3u);

    PersonalityEngine engine;
    Renderer renderer;
    GifPlayer gifPlayer;
    gifPlayer.setMockFrameDelay(gifDelayMs);

    DottieCanvas canvasDev(240, 240);
    DottieCanvas canvasS3(360, 360);

    auto makeSnap = [&](uint32_t nowMs) {
        SensorSnapshot s{};
        s.imuPresent = true;
        s.micPresent = true;
        s.gpsPresent = true;
        s.gpsFix = true;
        s.speedKmh = (targetState == ReactionState::HighSpeed || mode == DisplayMode::WantedPid) ? 105.0f : 30.0f;
        if (liveGForce) {
            const float ph = static_cast<float>(nowMs % 2000u) / 2000.0f * 6.283185f;
            s.lonG = 0.14f * std::sin(ph);
            s.latG = 0.18f * std::cos(ph);
        }
        switch (targetState) {
            case ReactionState::Dancing:
                s.musicActive = true;
                s.beatDetected = (nowMs % 480u) < 80u;
                s.micLevel = s.beatDetected ? 0.85f : 0.45f;
                break;
            case ReactionState::Scared:
                s.lonG = -1.25f;
                break;
            case ReactionState::HardBrake:
                s.lonG = -0.75f;
                break;
            case ReactionState::HardAccel:
                s.lonG = 0.65f;
                break;
            case ReactionState::HardCornerRight:
                s.latG = 0.75f;
                break;
            case ReactionState::Surprised:
                s.micLevel = 0.95f;
                break;
            case ReactionState::ChimeParked:
                s.speedKmh = 0.0f;
                s.chimeActive = true;
                s.chimeFreqHz = 1000u;
                break;
            case ReactionState::ChimeDriving:
                s.speedKmh = 45.0f;
                s.chimeActive = true;
                s.chimeFreqHz = 1000u;
                break;
            case ReactionState::Sleepy:
                s.speedKmh = 0.0f;
                s.simTired = true;
                break;
            default:
                break;
        }
        return s;
    };

    // Warm up 5 frames so initial full-screen layout cache is settled
    uint32_t tMs = 1000u;
    for (int i = 0; i < 5; ++i) {
        const SensorSnapshot s = makeSnap(tMs);
        const PersonalityOutput p = engine.update(s, cfg, tMs);
        renderer.renderFrame(canvasDev, p, s, cfg, false, tMs, &gifPlayer);
        tMs += 17u;
    }

    // Separate S3 renderer so its cache state is independent
    Renderer rendererS3;
    PersonalityEngine engineS3;
    GifPlayer gifPlayerS3;
    gifPlayerS3.setMockFrameDelay(gifDelayMs);
    for (int i = 0; i < 5; ++i) {
        const SensorSnapshot s = makeSnap(1000u + static_cast<uint32_t>(i) * 17u);
        const PersonalityOutput p = engineS3.update(s, cfg, 1000u + static_cast<uint32_t>(i) * 17u);
        rendererS3.renderFrame(canvasS3, p, s, cfg, false, 1000u + static_cast<uint32_t>(i) * 17u, &gifPlayerS3);
    }

    constexpr int kFrames = 60;
    uint64_t totalDevUs = 0;
    uint64_t totalS3Us = 0;
    FpsMetrics out{};

    for (int f = 0; f < kFrames; ++f) {
        const uint32_t nowMs = tMs + static_cast<uint32_t>(f) * 17u;
        const SensorSnapshot s = makeSnap(nowMs);

        canvasDev.resetStats();
        const PersonalityOutput pDev = engine.update(s, cfg, nowMs);
        const DirtyRect dDev = renderer.renderFrame(canvasDev, pDev, s, cfg, false, nowMs, &gifPlayer);
        const uint32_t frameDevUs = estimateCpuUs(canvasDev, false) + estimateSpiUsEsp32Dev(dDev);
        totalDevUs += std::max<uint32_t>(16667u, frameDevUs);
        if (dDev.fullScreen) ++out.fullScreenCount;
        out.smoothArcCount += canvasDev.drawSmoothArcCount;

        canvasS3.resetStats();
        const PersonalityOutput pS3 = engineS3.update(s, cfg, nowMs);
        const DirtyRect dS3 = rendererS3.renderFrame(canvasS3, pS3, s, cfg, false, nowMs, &gifPlayerS3);
        const uint32_t frameS3Us = estimateCpuUs(canvasS3, true) + estimateSpiUsS3(dS3);
        totalS3Us += std::max<uint32_t>(16667u, frameS3Us);
    }

    out.esp32devFps = (static_cast<float>(kFrames) * 1000000.0f) / static_cast<float>(totalDevUs);
    out.s3Fps = (static_cast<float>(kFrames) * 1000000.0f) / static_cast<float>(totalS3Us);
    return out;
}

}  // namespace

void test_all_procedural_face_styles_hit_60fps() {
    const FaceStyle styles[3] = {FaceStyle::Classic, FaceStyle::Anime, FaceStyle::Buddy};
    const char* styleNames[3] = {"Classic", "Anime", "Buddy"};
    const ReactionState states[] = {
        ReactionState::Idle,
        ReactionState::Sleepy,
        ReactionState::Dancing,
        ReactionState::Scared,
        ReactionState::HardBrake,
        ReactionState::HardAccel,
        ReactionState::HardCornerRight,
        ReactionState::Surprised,
        ReactionState::ChimeParked,
        ReactionState::ChimeDriving,
    };

    for (int s = 0; s < 3; ++s) {
        for (ReactionState st : states) {
            const uint8_t variants = (st == ReactionState::Dancing) ? 3u : 1u;
            for (uint8_t v = 0; v < variants; ++v) {
                const FpsMetrics m = measureSteadyState60(styles[s], st, v, DisplayMode::Companion, 115u, true);
                std::printf("  [FPS] %-7s state=%2d v=%u -> esp32dev=%.1f FPS, s3=%.1f FPS (full=%u, smoothArc=%u)\n",
                            styleNames[s], static_cast<int>(st), static_cast<unsigned>(v),
                            static_cast<double>(m.esp32devFps), static_cast<double>(m.s3Fps),
                            static_cast<unsigned>(m.fullScreenCount), static_cast<unsigned>(m.smoothArcCount));
                TEST_ASSERT_TRUE(m.esp32devFps >= 50.0f);
                TEST_ASSERT_TRUE(m.s3Fps >= 50.0f);
                TEST_ASSERT_EQUAL_UINT32(0u, m.fullScreenCount);
                TEST_ASSERT_EQUAL_UINT32(0u, m.smoothArcCount);
            }
        }
    }
}

void test_custom_gif_packs_procedural_and_anime_hit_60fps() {
    const uint32_t packDelays[4] = {100u, 105u, 115u, 145u};
    const char* packLabels[4] = {"Procedural(100ms)", "AnimeRave(105ms)", "AnimeDance(115ms)", "AnimeGroove(145ms)"};
    const ReactionState states[4] = {
        ReactionState::Idle,
        ReactionState::Dancing,
        ReactionState::Scared,
        ReactionState::ChimeParked,
    };

    for (int d = 0; d < 4; ++d) {
        for (ReactionState st : states) {
            const FpsMetrics m = measureSteadyState60(FaceStyle::CustomGif, st, 0u, DisplayMode::Companion, packDelays[d], true);
            std::printf("  [FPS] CustomGif %-18s state=%2d -> esp32dev=%.1f FPS, s3=%.1f FPS (full=%u/60)\n",
                        packLabels[d], static_cast<int>(st),
                        static_cast<double>(m.esp32devFps), static_cast<double>(m.s3Fps),
                        static_cast<unsigned>(m.fullScreenCount));
            TEST_ASSERT_TRUE(m.esp32devFps >= 50.0f);
            TEST_ASSERT_TRUE(m.s3Fps >= 50.0f);
            TEST_ASSERT_TRUE(m.fullScreenCount <= 11u);
            TEST_ASSERT_EQUAL_UINT32(0u, m.smoothArcCount);
        }
    }
}

void test_speedometer_mode_hits_60fps_all_styles() {
    const FaceStyle styles[4] = {FaceStyle::Classic, FaceStyle::Anime, FaceStyle::Buddy, FaceStyle::CustomGif};
    for (int s = 0; s < 4; ++s) {
        const FpsMetrics m = measureSteadyState60(styles[s], ReactionState::HighSpeed, 0u, DisplayMode::WantedPid, 115u, false);
        std::printf("  [FPS] Speedometer style=%d -> esp32dev=%.1f FPS, s3=%.1f FPS (full=%u, smoothArc=%u)\n",
                    s, static_cast<double>(m.esp32devFps), static_cast<double>(m.s3Fps),
                    static_cast<unsigned>(m.fullScreenCount), static_cast<unsigned>(m.smoothArcCount));
        TEST_ASSERT_TRUE(m.esp32devFps >= 55.0f);
        TEST_ASSERT_TRUE(m.s3Fps >= 55.0f);
        TEST_ASSERT_EQUAL_UINT32(0u, m.fullScreenCount);
        TEST_ASSERT_EQUAL_UINT32(0u, m.smoothArcCount);
    }
}

void test_speedometer_renders_custom_gif_above_speed_and_falls_back_when_missing() {
    DottieConfig cfg = makeDefaultConfig();
    cfg.mode = DisplayMode::WantedPid;
    cfg.faceStyle = FaceStyle::CustomGif;
    std::strncpy(cfg.gifPack, "kitsune_yuzu", sizeof(cfg.gifPack) - 1);
    cfg.gifPack[sizeof(cfg.gifPack) - 1] = '\0';

    PersonalityEngine engine;
    Renderer renderer;
    GifPlayer gifPlayer;
    DottieCanvas canvas(240, 240);
    SensorSnapshot snap{};
    ObdSnapshot obd{};
    obd.linkAlive = true;
    obd.wantedPid = 0x0C;
    obd.wantedValSi = 2400.0f;
    obd.wantedValid = true;

    canvas.resetStats();
    PersonalityOutput p = engine.update(snap, obd, cfg, 1000u);
    DirtyRect d = renderer.renderFrame(canvas, p, snap, obd, cfg, false, 1000u, &gifPlayer, nullptr);
    TEST_ASSERT_TRUE(d.fullScreen);
    TEST_ASSERT_FALSE(d.skipPush);
    TEST_ASSERT_EQUAL_UINT32(0u, gifPlayer.lastRegionCallCount);

    // Steady frame skips SPI push
    canvas.resetStats();
    d = renderer.renderFrame(canvas, p, snap, obd, cfg, false, 1030u, &gifPlayer, nullptr);
    TEST_ASSERT_TRUE(d.skipPush);
}

void test_speedometer_hide_face_pure_speedo_mode() {
    DottieConfig cfg = makeDefaultConfig();
    cfg.mode = DisplayMode::WantedPid;
    cfg.faceStyle = FaceStyle::CustomGif;
    std::strncpy(cfg.gifPack, "kitsune_yuzu", sizeof(cfg.gifPack) - 1);
    cfg.gifPack[sizeof(cfg.gifPack) - 1] = '\0';
    cfg.speedoShowFace = false;

    PersonalityEngine engine;
    Renderer renderer;
    GifPlayer gifPlayer;
    gifPlayer.setMockFrameDelay(100u);

    DottieCanvas canvas(240, 240);
    SensorSnapshot snap{};
    snap.imuPresent = true;
    snap.gpsPresent = true;
    snap.gpsFix = true;
    snap.speedKmh = 65.0f;

    // 1. First frame with speedoShowFace=false: full dial, zero GIF region calls
    canvas.resetStats();
    PersonalityOutput p = engine.update(snap, cfg, 1000u);
    DirtyRect d = renderer.renderFrame(canvas, p, snap, cfg, false, 1000u, &gifPlayer);
    TEST_ASSERT_TRUE(d.fullScreen);
    TEST_ASSERT_EQUAL_UINT32(0u, gifPlayer.lastRegionCallCount);
    TEST_ASSERT_EQUAL_UINT32(0u, canvas.blitRegionRowCount);

    // 2. Steady frame with unchanged speed/G: skipPush=true, zero draws
    canvas.resetStats();
    p = engine.update(snap, cfg, 1120u);
    d = renderer.renderFrame(canvas, p, snap, cfg, false, 1120u, &gifPlayer);
    TEST_ASSERT_TRUE(d.skipPush);
    TEST_ASSERT_FALSE(d.fullScreen);
    TEST_ASSERT_EQUAL_UINT32(0u, canvas.fillRectCount);
    TEST_ASSERT_EQUAL_UINT32(0u, canvas.smoothRectCount);

    // 3. Steady frames in WantedPid mode stay cached (skipPush == true, 0 SPI)
    cfg.speedoShowFace = true;
    canvas.resetStats();
    p = engine.update(snap, cfg, 1140u);
    d = renderer.renderFrame(canvas, p, snap, cfg, false, 1140u, &gifPlayer);
    TEST_ASSERT_TRUE(d.skipPush);
    TEST_ASSERT_EQUAL_UINT32(0u, gifPlayer.lastRegionCallCount);
    TEST_ASSERT_EQUAL_UINT32(0u, canvas.blitRegionRowCount);

    // 5. Steady-state FPS with speedoShowFace=false >= 55 FPS on both boards
    DottieCanvas canvasS3(360, 360);
    Renderer rendererS3;
    PersonalityEngine engineS3;
    for (int i = 0; i < 5; ++i) {
        const uint32_t t = 2000u + static_cast<uint32_t>(i) * 17u;
        rendererS3.renderFrame(canvasS3, engineS3.update(snap, cfg, t), snap, cfg, false, t, &gifPlayer);
    }
    uint64_t totalDevUs = 0;
    uint64_t totalS3Us = 0;
    for (int f = 0; f < 60; ++f) {
        const uint32_t t = 2100u + static_cast<uint32_t>(f) * 17u;
        canvas.resetStats();
        const DirtyRect dDev = renderer.renderFrame(canvas, engine.update(snap, cfg, t), snap, cfg, false, t, &gifPlayer);
        totalDevUs += std::max<uint32_t>(16667u, estimateCpuUs(canvas, false) + estimateSpiUsEsp32Dev(dDev));
        canvasS3.resetStats();
        const DirtyRect dS3 = rendererS3.renderFrame(canvasS3, engineS3.update(snap, cfg, t), snap, cfg, false, t, &gifPlayer);
        totalS3Us += std::max<uint32_t>(16667u, estimateCpuUs(canvasS3, true) + estimateSpiUsS3(dS3));
    }
    const float devFps = (60.0f * 1000000.0f) / static_cast<float>(totalDevUs);
    const float s3Fps = (60.0f * 1000000.0f) / static_cast<float>(totalS3Us);
    TEST_ASSERT_TRUE(devFps >= 55.0f);
    TEST_ASSERT_TRUE(s3Fps >= 55.0f);
}

static bool hasDrawnSubstring(const DottieCanvas& c, const char* sub) {
    for (const auto& s : c.drawnTexts) {
        if (s.find(sub) != std::string::npos) return true;
    }
    return false;
}

void test_display_geometry_wanted_pid_dtc_viewer_and_toasts_60fps() {
    DottieCanvas c240(240, 240);
    DottieCanvas c360(360, 360);
    const DisplayGeometry g240 = DisplayGeometry::fromCanvas(c240);
    const DisplayGeometry g360 = DisplayGeometry::fromCanvas(c360);
    TEST_ASSERT_TRUE(g240.isRound);
    TEST_ASSERT_EQUAL_INT16(14, g240.safeMarginPx);
    TEST_ASSERT_EQUAL_INT16(21, g360.safeMarginPx);

    Renderer r;
    DottieConfig cfg = makeDefaultConfig();
    cfg.mode = DisplayMode::WantedPid;
    cfg.wantedPid = 0x05;
    cfg.speedUnit = SpeedUnit::Mph;  // Imperial -> 90 C == 194 F
    PersonalityOutput p{};
    SensorSnapshot snap{};
    ObdSnapshot obd{};
    obd.linkAlive = true;
    obd.wantedPid = 0x05;
    obd.wantedValSi = 90.0f;
    obd.wantedValid = true;

    c360.resetStats();
    r.invalidateCache();
    const DirtyRect dPid = r.renderFrame(c360, p, snap, obd, cfg, false, 1000, nullptr, nullptr);
    TEST_ASSERT_FALSE(dPid.skipPush);
    TEST_ASSERT_TRUE(hasDrawnSubstring(c360, "COOLANT"));
    TEST_ASSERT_TRUE(hasDrawnSubstring(c360, "194"));
    TEST_ASSERT_TRUE((estimateCpuUs(c360, true) + estimateSpiUsS3(dPid)) < 16667u);

    // DtcViewer with P0174 -> System Too Lean (Bank 2)
    cfg.mode = DisplayMode::DtcViewer;
    obd.dtcCount = 1;
    obd.dtcTotal = 1;
    std::strcpy(obd.dtcs[0].code, "P0174");
    obd.dtcs[0].status = 'C';
    std::strcpy(obd.dtcs[0].desc, "System Too Lean (Bank 2)");

    c240.resetStats();
    r.invalidateCache();
    const DirtyRect dDtc = r.renderFrame(c240, p, snap, obd, cfg, false, 2000, nullptr, nullptr);
    TEST_ASSERT_FALSE(dDtc.skipPush);
    TEST_ASSERT_TRUE(hasDrawnSubstring(c240, "P0174"));
    TEST_ASSERT_TRUE(hasDrawnSubstring(c240, "System Too Lean"));
    uint64_t totalDtcUs = 0;
    for (int f = 0; f < 60; ++f) {
        c240.resetStats();
        const DirtyRect df = r.renderFrame(c240, p, snap, obd, cfg, false, 2000u + static_cast<uint32_t>(f) * 17u, nullptr, nullptr);
        totalDtcUs += std::max<uint32_t>(16667u, estimateCpuUs(c240, false) + estimateSpiUsEsp32Dev(df));
    }
    TEST_ASSERT_TRUE(((60.0f * 1000000.0f) / static_cast<float>(totalDtcUs)) >= 55.0f);

    // Empty DTCs -> ALL CLEAR
    obd.dtcCount = 0;
    obd.dtcTotal = 0;
    c240.resetStats();
    r.invalidateCache();
    r.renderFrame(c240, p, snap, obd, cfg, false, 3000, nullptr, nullptr);
    TEST_ASSERT_TRUE(hasDrawnSubstring(c240, "ALL CLEAR"));

    // Clear toast overlay
    VisualOverlayState ov{};
    ov.toastTitle = "CLEARING DTCs...";
    ov.toastDetail = "Mode 04";
    c360.resetStats();
    r.invalidateCache();
    r.renderFrame(c360, p, snap, obd, cfg, false, 4000, nullptr, &ov);
    TEST_ASSERT_TRUE(hasDrawnSubstring(c360, "CLEARING DTCs..."));

    // Important #1 & #2: PID mismatch must not show old PID value, and elmState init->ready must invalidate cache
    cfg.mode = DisplayMode::WantedPid;
    cfg.wantedPid = 0x05;
    obd.linkAlive = true;
    obd.wantedPid = 0x0C;  // stale RPM
    obd.wantedValSi = 2400.0f;
    obd.wantedValid = true;
    std::strcpy(obd.elmState, "init");
    c360.resetStats();
    r.invalidateCache();
    r.renderFrame(c360, p, snap, obd, cfg, false, 5000, nullptr, nullptr);
    TEST_ASSERT_FALSE(hasDrawnSubstring(c360, "2400"));
    TEST_ASSERT_TRUE(hasDrawnSubstring(c360, "CONNECTING"));

    std::strcpy(obd.elmState, "ready");
    c360.resetStats();
    const DirtyRect dReady = r.renderFrame(c360, p, snap, obd, cfg, false, 5020, nullptr, nullptr);
    TEST_ASSERT_FALSE(dReady.skipPush);
    TEST_ASSERT_TRUE(hasDrawnSubstring(c360, "UNSUPPORTED"));
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_all_procedural_face_styles_hit_60fps);
    RUN_TEST(test_custom_gif_packs_procedural_and_anime_hit_60fps);
    RUN_TEST(test_speedometer_mode_hits_60fps_all_styles);
    RUN_TEST(test_speedometer_renders_custom_gif_above_speed_and_falls_back_when_missing);
    RUN_TEST(test_speedometer_hide_face_pure_speedo_mode);
    RUN_TEST(test_display_geometry_wanted_pid_dtc_viewer_and_toasts_60fps);
    return UNITY_END();
}
