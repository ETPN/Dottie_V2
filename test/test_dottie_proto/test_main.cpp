#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "ObdTypes.h"
#include "PidCatalog.h"
#include "ProtoCrc.h"
#include "ProtoFrame.h"

void setUp() {}
void tearDown() {}

void test_crc16_ccitt_false_standard_vector() {
    const char* vec = "123456789";
    TEST_ASSERT_EQUAL_HEX16(0x29B1u, ProtoCrc::ccittFalse(reinterpret_cast<const uint8_t*>(vec), 9));
}

void test_frame_encode_and_validate_rejects_bad_crc_and_oversize() {
    char frame[ProtoFrame::kMaxFrameLen + 64]{};
    TEST_ASSERT_TRUE(ProtoFrame::encode("{\"t\":\"cmd\",\"op\":\"scan_dtc\"}", frame, sizeof(frame)));

    const char* jsonStart = nullptr;
    size_t jsonLen = 0;
    const size_t len = std::strlen(frame);
    TEST_ASSERT_TRUE(ProtoFrame::validateAndExtract(frame, len, jsonStart, jsonLen));
    TEST_ASSERT_EQUAL_UINT32(27, static_cast<uint32_t>(jsonLen));

    // Mutate one byte -> CRC mismatch
    frame[5] = 'X';
    TEST_ASSERT_FALSE(ProtoFrame::validateAndExtract(frame, len, jsonStart, jsonLen));

    // Missing checksum delimiter
    const char* noCrc = "{\"t\":\"cmd\"}\n";
    TEST_ASSERT_FALSE(ProtoFrame::validateAndExtract(noCrc, std::strlen(noCrc), jsonStart, jsonLen));

    // Oversize line (> kMaxFrameLen)
    char big[ProtoFrame::kMaxFrameLen + 32];
    std::memset(big, 'a', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    TEST_ASSERT_FALSE(ProtoFrame::validateAndExtract(big, sizeof(big) - 1, jsonStart, jsonLen));
}

void test_all_six_message_types_round_trip() {
    char frame[ProtoFrame::kMaxFrameLen]{};
    ProtoMessage decoded{};

    // 1. st
    ObdStatusMsg st{};
    std::strcpy(st.bt, "up");
    std::strcpy(st.elm, "ready");
    std::strcpy(st.proto, "ISO15765-4");
    std::strcpy(st.mac, "00:1D:A5:01:02:03");
    st.cfgApplied = true;
    TEST_ASSERT_TRUE(ProtoFrame::encodeStatus(st, frame, sizeof(frame)));
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(frame, std::strlen(frame), decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Status, decoded.type);
    TEST_ASSERT_EQUAL_STRING("up", decoded.status.bt);
    TEST_ASSERT_EQUAL_STRING("ready", decoded.status.elm);
    TEST_ASSERT_TRUE(decoded.status.cfgApplied);

    // 2. pid
    ObdPidMsg pid{};
    pid.id = 0x05;
    pid.val = 90.0f;
    pid.ok = true;
    pid.hasRpm = true;
    pid.rpm = 2150.0f;
    pid.hasSpd = true;
    pid.spd = 64.0f;
    pid.hasClt = true;
    pid.clt = 90.0f;
    std::strcpy(pid.sup, "BE3FA8138000000000000000");
    TEST_ASSERT_TRUE(ProtoFrame::encodePid(pid, frame, sizeof(frame)));
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(frame, std::strlen(frame), decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Pid, decoded.type);
    TEST_ASSERT_EQUAL_UINT8(0x05, decoded.pid.id);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, decoded.pid.val);
    TEST_ASSERT_EQUAL_STRING("BE3FA8138000000000000000", decoded.pid.sup);

    // 3. ack
    ObdAckMsg ack{};
    std::strcpy(ack.op, "clear_dtc");
    ack.ok = true;
    std::strcpy(ack.msg, "DTCs Cleared");
    TEST_ASSERT_TRUE(ProtoFrame::encodeAck(ack, frame, sizeof(frame)));
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(frame, std::strlen(frame), decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Ack, decoded.type);
    TEST_ASSERT_TRUE(decoded.ack.ok);
    TEST_ASSERT_EQUAL_STRING("DTCs Cleared", decoded.ack.msg);

    // 4. cfg
    ObdCfgMsg cfg{};
    cfg.pid = 0x0C;
    std::strcpy(cfg.btName, "OBDII");
    std::strcpy(cfg.btPin, "1234");
    cfg.tankL = 62.5f;
    TEST_ASSERT_TRUE(ProtoFrame::encodeCfg(cfg, frame, sizeof(frame)));
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(frame, std::strlen(frame), decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Cfg, decoded.type);
    TEST_ASSERT_EQUAL_UINT8(0x0C, decoded.cfg.pid);
    TEST_ASSERT_EQUAL_STRING("OBDII", decoded.cfg.btName);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.5f, decoded.cfg.tankL);

    // cfg default tankL when missing in JSON
    char legacyCfgFrame[ProtoFrame::kMaxFrameLen]{};
    TEST_ASSERT_TRUE(ProtoFrame::encode("{\"t\":\"cfg\",\"pid\":12,\"btName\":\"OBDII\",\"btMac\":\"\",\"btPin\":\"1234\"}",
                                        legacyCfgFrame, sizeof(legacyCfgFrame)));
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(legacyCfgFrame, std::strlen(legacyCfgFrame), decoded));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, decoded.cfg.tankL);

    // 5. cmd
    ObdCmdMsg cmd{};
    std::strcpy(cmd.op, "clear_dtc");
    TEST_ASSERT_TRUE(ProtoFrame::encodeCmd(cmd, frame, sizeof(frame)));
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(frame, std::strlen(frame), decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Cmd, decoded.type);
    TEST_ASSERT_EQUAL_STRING("clear_dtc", decoded.cmd.op);
}

void test_max_capacity_dtc_frame_fits_within_1536_bytes() {
    ObdDtcMsg dtc{};
    dtc.seq = 7;
    dtc.mil = true;
    dtc.tot = ObdDtcMsg::kMaxDtcs;
    dtc.count = ObdDtcMsg::kMaxDtcs;
    for (size_t i = 0; i < ObdDtcMsg::kMaxDtcs; ++i) {
        std::snprintf(dtc.entries[i].code, sizeof(dtc.entries[i].code), "P01%02u", static_cast<unsigned>(i));
        dtc.entries[i].status = (i % 2 == 0) ? 'C' : 'P';
        std::memset(dtc.entries[i].desc, 'A', ObdDtcMsg::kMaxDescLen);
        dtc.entries[i].desc[ObdDtcMsg::kMaxDescLen] = '\0';
    }

    char frame[ProtoFrame::kMaxFrameLen + 64]{};
    TEST_ASSERT_TRUE(ProtoFrame::encodeDtc(dtc, frame, sizeof(frame)));
    const size_t len = std::strlen(frame);
    TEST_ASSERT_TRUE(len <= ProtoFrame::kMaxFrameLen);

    ProtoMessage decoded{};
    TEST_ASSERT_TRUE(ProtoFrame::decodeLine(frame, len, decoded));
    TEST_ASSERT_EQUAL(ProtoMsgType::Dtc, decoded.type);
    TEST_ASSERT_EQUAL_UINT8(12, decoded.dtc.count);
    TEST_ASSERT_EQUAL_UINT16(12, decoded.dtc.tot);
    TEST_ASSERT_EQUAL_STRING("P0100", decoded.dtc.entries[0].code);
    TEST_ASSERT_EQUAL_CHAR('C', decoded.dtc.entries[0].status);
    TEST_ASSERT_EQUAL_UINT32(80, static_cast<uint32_t>(std::strlen(decoded.dtc.entries[11].desc)));
}

void test_pid_catalog_21_pids_formulas_units_and_support_mask() {
    TEST_ASSERT_EQUAL_UINT32(21, static_cast<uint32_t>(PidCatalog::count()));

    float v = 0.0f;
    // 0x0C RPM: (0x1A*256 + 0xF8)/4 = 1726.0
    const uint8_t rpmBytes[2] = {0x1A, 0xF8};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x0C, rpmBytes, 2, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1726.0f, v);

    // 0x05 Coolant: 0x82 (130) - 40 = 90 C -> 194 F
    const uint8_t cltBytes[1] = {0x82};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x05, cltBytes, 1, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, v);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 194.0f, PidCatalog::toDisplayValue(0x05, v, true));
    TEST_ASSERT_EQUAL_STRING("F", PidCatalog::unitLabel(0x05, true));
    TEST_ASSERT_EQUAL_STRING("C", PidCatalog::unitLabel(0x05, false));

    // 0x0D Speed: 100 km/h -> 62.137 MPH
    const uint8_t spdBytes[1] = {100};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x0D, spdBytes, 1, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, v);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 62.137f, PidCatalog::toDisplayValue(0x0D, v, true));

    // 0x0B MAP: 100 kPa -> 14.5038 PSI
    const uint8_t mapBytes[1] = {100};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x0B, mapBytes, 1, v));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 14.504f, PidCatalog::toDisplayValue(0x0B, v, true));

    // 0x06 STFT: 128 -> 0%
    const uint8_t ftBytes[1] = {128};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x06, ftBytes, 1, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, v);

    // 0x42 Control Module Voltage: 0x3520 = 13600 mV = 13.6 V
    const uint8_t voltBytes[2] = {0x35, 0x20};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x42, voltBytes, 2, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 13.6f, v);

    // 0x0E Timing advance: 128/2 - 64 = 0.0 deg
    const uint8_t ignBytes[1] = {128};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x0E, ignBytes, 1, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, v);

    // 0x10 MAF: 1000 / 100 = 10.0 g/s
    const uint8_t mafBytes[2] = {0x03, 0xE8};
    TEST_ASSERT_TRUE(PidCatalog::decodeMode01(0x10, mafBytes, 2, v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, v);

    // 24-hex-char support mask:
    // 0100: bit for 0x05 is bit (32 - 5) = 27 -> 0x08000000
    // 0120: bit for 0x2F (offset 15 from 0x20) is bit (32 - 15) = 17 -> 0x00020000
    // 0140: bit for 0x42 (offset 2) is bit 30 -> 0x40000000; 0x46 (offset 6) is bit 26 -> 0x04000000 => 0x44000000
    const char* mask = "080000000002000044000000";
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(mask, 0x05));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(mask, 0x2F));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(mask, 0x42));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(mask, 0x46));
    TEST_ASSERT_FALSE(PidCatalog::isSupportedInMask(mask, 0x0C));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(mask, 0xFE));

    // Derived PIDs: isDerivedPid, unit conversion, and composite support masks
    TEST_ASSERT_TRUE(PidCatalog::isDerivedPid(0xF0));
    TEST_ASSERT_TRUE(PidCatalog::isDerivedPid(0xF1));
    TEST_ASSERT_TRUE(PidCatalog::isDerivedPid(0xF2));
    TEST_ASSERT_TRUE(PidCatalog::isDerivedPid(0xF3));
    TEST_ASSERT_FALSE(PidCatalog::isDerivedPid(0x0C));
    TEST_ASSERT_FALSE(PidCatalog::isDerivedPid(0xFE));

    TEST_ASSERT_FLOAT_WITHIN(0.05f, 23.52f, PidCatalog::toDisplayValue(0xF0, 10.0f, true));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 23.52f, PidCatalog::toDisplayValue(0xF1, 10.0f, true));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 62.14f, PidCatalog::toDisplayValue(0xF2, 100.0f, true));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.00f, PidCatalog::toDisplayValue(0xF3, 3.78541f, true));
    TEST_ASSERT_EQUAL_STRING("MPG", PidCatalog::unitLabel(0xF0, true));
    TEST_ASSERT_EQUAL_STRING("KM/L", PidCatalog::unitLabel(0xF0, false));
    TEST_ASSERT_EQUAL_STRING("MI", PidCatalog::unitLabel(0xF2, true));
    TEST_ASSERT_EQUAL_STRING("KM", PidCatalog::unitLabel(0xF2, false));
    TEST_ASSERT_EQUAL_STRING("GPH", PidCatalog::unitLabel(0xF3, true));
    TEST_ASSERT_EQUAL_STRING("L/H", PidCatalog::unitLabel(0xF3, false));

    // 0x0D (bit 19 -> 0x00080000) + 0x10 (bit 16 -> 0x00010000) = 0x00090000
    // 0x2F (bit 17 -> 0x00020000)
    const char* maskAllTrip = "000900000002000000000000";
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskAllTrip, 0xF0));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskAllTrip, 0xF1));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskAllTrip, 0xF2));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskAllTrip, 0xF3));

    const char* maskNoFuelLvl = "000900000000000000000000";
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskNoFuelLvl, 0xF0));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskNoFuelLvl, 0xF1));
    TEST_ASSERT_FALSE(PidCatalog::isSupportedInMask(maskNoFuelLvl, 0xF2));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskNoFuelLvl, 0xF3));

    const char* maskMafOnly = "000100000000000000000000";
    TEST_ASSERT_FALSE(PidCatalog::isSupportedInMask(maskMafOnly, 0xF0));
    TEST_ASSERT_FALSE(PidCatalog::isSupportedInMask(maskMafOnly, 0xF1));
    TEST_ASSERT_FALSE(PidCatalog::isSupportedInMask(maskMafOnly, 0xF2));
    TEST_ASSERT_TRUE(PidCatalog::isSupportedInMask(maskMafOnly, 0xF3));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_crc16_ccitt_false_standard_vector);
    RUN_TEST(test_frame_encode_and_validate_rejects_bad_crc_and_oversize);
    RUN_TEST(test_all_six_message_types_round_trip);
    RUN_TEST(test_max_capacity_dtc_frame_fits_within_1536_bytes);
    RUN_TEST(test_pid_catalog_21_pids_formulas_units_and_support_mask);
    return UNITY_END();
}
