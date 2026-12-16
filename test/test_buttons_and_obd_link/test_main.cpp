#include <unity.h>

#include <cstring>

#include "ButtonController.h"
#include "ConfigModel.h"
#include "ObdLink.h"
#include "ProtoFrame.h"

void setUp() {}
void tearDown() {}

namespace {

void tapMode(ButtonController& btn, uint32_t& t, uint32_t holdMs = 60) {
    t += 40;
    btn.update(true, false, t);
    t += 35;
    btn.update(true, false, t);
    t += holdMs;
    btn.update(false, false, t);
    t += 35;
    btn.update(false, false, t);
}

}  // namespace

void test_config_v2_defaults_and_sanitize() {
    DottieConfig cfg = makeDefaultConfig();
    TEST_ASSERT_EQUAL(DisplayMode::Companion, cfg.mode);
    TEST_ASSERT_EQUAL_UINT8(0x0C, cfg.wantedPid);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, cfg.tankCapacityL);
    TEST_ASSERT_EQUAL_STRING("OBDII", cfg.btName);
    TEST_ASSERT_EQUAL_STRING("", cfg.btMac);
    TEST_ASSERT_EQUAL_STRING("1234", cfg.btPin);

    cfg.wantedPid = 0xAA;  // invalid
    cfg.tankCapacityL = 500.0f;
    cfg.mode = static_cast<DisplayMode>(9);
    sanitizeConfig(cfg);
    TEST_ASSERT_EQUAL_UINT8(0x0C, cfg.wantedPid);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 200.0f, cfg.tankCapacityL);
    TEST_ASSERT_EQUAL(DisplayMode::Companion, cfg.mode);

    cfg.tankCapacityL = 5.0f;
    sanitizeConfig(cfg);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 15.0f, cfg.tankCapacityL);

    cfg.tankCapacityL = 0.0f / 0.0f;  // NaN
    sanitizeConfig(cfg);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, cfg.tankCapacityL);

    // Queue config transmits tankL
    ObdLink link;
    cfg.tankCapacityL = 60.5f;
    link.queueConfig(cfg);
    char txOut[ProtoFrame::kMaxFrameLen]{};
    TEST_ASSERT_TRUE(link.takePendingTx(txOut, sizeof(txOut)));
    ProtoMessage decoded{};
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(txOut, std::strlen(txOut), decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Cfg, decoded.type);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.5f, decoded.cfg.tankL);
}

void test_button_controller_1x_2x_3x_4x_long_and_aux() {
    ButtonController btn;
    uint32_t t = 1000;
    btn.reset(false, false, t);

    // 1x -> ShortPress after 380 ms window
    tapMode(btn, t);
    TEST_ASSERT_EQUAL(ButtonAction::None, btn.update(false, false, t));
    t += 400;
    TEST_ASSERT_EQUAL(ButtonAction::ShortPress, btn.update(false, false, t));

    // 2x -> DoublePress after 380 ms window
    tapMode(btn, t);
    t += 120;
    tapMode(btn, t);
    t += 400;
    TEST_ASSERT_EQUAL(ButtonAction::DoublePress, btn.update(false, false, t));

    // Review Focus #4: 3x -> None (must NEVER trigger QuadPress)
    tapMode(btn, t);
    t += 120;
    tapMode(btn, t);
    t += 120;
    tapMode(btn, t);
    t += 400;
    TEST_ASSERT_EQUAL(ButtonAction::None, btn.update(false, false, t));

    // 4x -> QuadPress fires immediately on 4th release!
    ButtonAction fourthAct = ButtonAction::None;
    for (int i = 0; i < 4; ++i) {
        t += 40;
        btn.update(true, false, t);
        t += 35;
        btn.update(true, false, t);
        t += 50;
        const ButtonAction a1 = btn.update(false, false, t);
        t += 35;
        const ButtonAction a2 = btn.update(false, false, t);
        if (a1 != ButtonAction::None) fourthAct = a1;
        if (a2 != ButtonAction::None) fourthAct = a2;
        if (i < 3) {
            TEST_ASSERT_EQUAL(ButtonAction::None, fourthAct);
            t += 100;
        }
    }
    TEST_ASSERT_EQUAL(ButtonAction::QuadPress, fourthAct);

    // LongPress (>= 1200 ms)
    t += 100;
    btn.update(true, false, t);
    t += 35;
    btn.update(true, false, t);
    t += 1210;
    TEST_ASSERT_EQUAL(ButtonAction::LongPress, btn.update(true, false, t));
    t += 50;
    btn.update(false, false, t);
    t += 35;
    TEST_ASSERT_EQUAL(ButtonAction::None, btn.update(false, false, t));

    // AUX_BTN short & long
    t += 100;
    btn.update(false, true, t);
    t += 35;
    btn.update(false, true, t);
    t += 60;
    btn.update(false, false, t);
    t += 35;
    TEST_ASSERT_EQUAL(ButtonAction::AuxShortPress, btn.update(false, false, t));
}

void test_obd_link_watchdog_brownout_resync_and_no_dup_popup() {
    ObdLink link;
    DottieConfig cfg = makeDefaultConfig();
    char frame[ProtoFrame::kMaxFrameLen]{};
    char txOut[ProtoFrame::kMaxFrameLen]{};

    uint32_t t = 1000;
    ObdStatusMsg st{};
    std::strcpy(st.bt, "up");
    std::strcpy(st.elm, "ready");
    st.cfgApplied = false;
    TEST_ASSERT_TRUE(ProtoFrame::encodeStatus(st, frame, sizeof(frame)));
    link.feedBytes(reinterpret_cast<const uint8_t*>(frame), std::strlen(frame), t);
    link.update(t, cfg);
    TEST_ASSERT_TRUE(link.snapshot().linkAlive);
    // Should auto-queue cfg when st.cfgApplied == false
    TEST_ASSERT_TRUE(link.takePendingTx(txOut, sizeof(txOut)));

    // Receive DTC P0174 -> triggers new DTC alert once
    ObdDtcMsg dtc{};
    dtc.seq = 1;
    dtc.mil = true;
    dtc.tot = 1;
    dtc.count = 1;
    std::strcpy(dtc.entries[0].code, "P0174");
    dtc.entries[0].status = 'C';
    std::strcpy(dtc.entries[0].desc, "System Too Lean (Bank 2)");
    TEST_ASSERT_TRUE(ProtoFrame::encodeDtc(dtc, frame, sizeof(frame)));
    link.feedBytes(reinterpret_cast<const uint8_t*>(frame), std::strlen(frame), t + 50);
    TEST_ASSERT_TRUE(link.consumeNewDtcAlert());
    TEST_ASSERT_FALSE(link.consumeNewDtcAlert());

    // Review Focus #5: 3500 ms silence -> link down; then OBD reboots (st.cfg == false) + re-emits P0174
    link.update(t + 3600u, cfg);
    TEST_ASSERT_FALSE(link.snapshot().linkAlive);

    TEST_ASSERT_TRUE(ProtoFrame::encodeStatus(st, frame, sizeof(frame)));
    link.feedBytes(reinterpret_cast<const uint8_t*>(frame), std::strlen(frame), t + 3700u);
    link.update(t + 3700u, cfg);
    TEST_ASSERT_TRUE(link.snapshot().linkAlive);
    TEST_ASSERT_TRUE(link.takePendingTx(txOut, sizeof(txOut)));  // re-pushes cfg

    // Same P0174 re-emitted after reboot -> must NOT re-trigger 12s popup
    TEST_ASSERT_TRUE(ProtoFrame::encodeDtc(dtc, frame, sizeof(frame)));
    link.feedBytes(reinterpret_cast<const uint8_t*>(frame), std::strlen(frame), t + 3800u);
    TEST_ASSERT_FALSE(link.consumeNewDtcAlert());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_config_v2_defaults_and_sanitize);
    RUN_TEST(test_button_controller_1x_2x_3x_4x_long_and_aux);
    RUN_TEST(test_obd_link_watchdog_brownout_resync_and_no_dup_popup);
    return UNITY_END();
}
