#include <unity.h>

#include <cstring>
#include <queue>
#include <string>
#include <vector>

#include "Elm327Client.h"
#include "Elm327Parser.h"

void setUp() {}
void tearDown() {}

namespace {

class MockElmTransport : public IElmTransport {
public:
    bool connected = true;
    std::vector<std::string> txLog;
    std::queue<uint8_t> rxBytes;

    bool isConnected() const override { return connected; }
    bool writeLine(const char* cmd) override {
        txLog.emplace_back(cmd ? cmd : "");
        return connected;
    }
    int readByte() override {
        if (rxBytes.empty()) return -1;
        const uint8_t b = rxBytes.front();
        rxBytes.pop();
        return static_cast<int>(b);
    }

    void pushRx(const char* s) {
        while (*s != '\0') {
            rxBytes.push(static_cast<uint8_t>(*s++));
        }
    }
};

}  // namespace

void test_parser_clone_quirks_and_isotp_multiframe() {
    uint8_t bytes[64]{};
    size_t len = 0;
    bool isCan = false;

    // Review Focus #1: echoed command, spaces, SEARCHING...
    const char* raw1 = "0105\rSEARCHING...\r41 05 82 \r\r>";
    TEST_ASSERT_EQUAL(ElmParseStatus::Ok,
                      Elm327Parser::sanitizeAndExtractBytes(raw1, bytes, sizeof(bytes), len, isCan));
    TEST_ASSERT_FALSE(isCan);
    TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(len));
    TEST_ASSERT_EQUAL_HEX8(0x41, bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x05, bytes[1]);
    TEST_ASSERT_EQUAL_HEX8(0x82, bytes[2]);

    // Review Focus #2: CAN ISO-TP multi-frame Mode 03 response with 4 DTCs
    const char* rawCan = "0: 43 04 01 74 03 00\r1: 04 20 01 71 00 00\r>";
    TEST_ASSERT_EQUAL(ElmParseStatus::Ok,
                      Elm327Parser::sanitizeAndExtractBytes(rawCan, bytes, sizeof(bytes), len, isCan));
    TEST_ASSERT_TRUE(isCan);
    TEST_ASSERT_EQUAL_UINT32(12, static_cast<uint32_t>(len));
    TEST_ASSERT_EQUAL_HEX8(0x43, bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x04, bytes[1]);

    // Error / NO DATA / ATRV
    TEST_ASSERT_EQUAL(ElmParseStatus::NoData,
                      Elm327Parser::sanitizeAndExtractBytes("NO DATA\r>", bytes, sizeof(bytes), len, isCan));
    TEST_ASSERT_EQUAL(ElmParseStatus::BusError,
                      Elm327Parser::sanitizeAndExtractBytes("CAN ERROR\r>", bytes, sizeof(bytes), len, isCan));
    float volts = 0.0f;
    TEST_ASSERT_TRUE(Elm327Parser::parseAtrv("13.8V\r>", volts));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 13.8f, volts);
}

void test_elm_client_init_clone_quirks_and_1_to_4_companion_poll() {
    MockElmTransport tp;
    Elm327Client client;
    client.begin(tp);
    client.setWantedPid(0x05);

    uint32_t t = 100;
    client.update(t);
    TEST_ASSERT_EQUAL_STRING("ATZ", tp.txLog.back().c_str());

    // Simulate clone responses across init: ATZ -> ATE0 (echoed) -> ATL0 (?) -> ATS0 -> ATH0 -> ATSP0 -> 0100 -> 0120 -> 0140 -> ATDP
    const char* initReplies[] = {
        "ELM327 v2.1\r>",
        "ATE0\rOK\r>",
        "?\r>",  // ATL0 unsupported on cheap clone -> non-fatal
        "OK\r>", // ATS0
        "OK\r>", // ATH0
        "OK\r>", // ATSP0
        "SEARCHING...\r41 00 BE 3F A8 13\r>",
        "41 20 80 00 00 01\r>",
        "41 40 44 00 00 00\r>",
        "AUTO, ISO 15765-4 (CAN 11/500)\r>"
    };
    for (const char* r : initReplies) {
        t += 50;
        tp.pushRx(r);
        client.update(t);
    }

    TEST_ASSERT_EQUAL(ElmState::Ready, client.state());

    // Initial DTC scan (0101 -> 03 -> 07)
    t += 20;
    tp.pushRx("41 01 82 00 00 00\r>");  // MIL on
    client.update(t);
    t += 20;
    tp.pushRx("0: 43 02 01 74 03 00\r>");
    client.update(t);
    t += 20;
    tp.pushRx("47 00\r>");
    client.update(t);

    ObdDtcMsg dtc{};
    TEST_ASSERT_TRUE(client.consumeDtcEvent(dtc));
    TEST_ASSERT_TRUE(dtc.mil);
    TEST_ASSERT_EQUAL_UINT8(2, dtc.count);
    TEST_ASSERT_EQUAL_STRING("P0174", dtc.entries[0].code);
    TEST_ASSERT_EQUAL_STRING("System Too Lean (Bank 2)", dtc.entries[0].desc);

    // Next 4 PID polls: wanted 0x05 + 1:4 companion (0x0C, 0x0D)
    t += 20;
    tp.pushRx("41 05 82\r>");
    client.update(t);
    ObdPidMsg pid{};
    TEST_ASSERT_TRUE(client.consumePidEvent(pid));
    TEST_ASSERT_EQUAL_UINT8(0x05, pid.id);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, pid.val);
}

void test_elm_client_clear_dtc_offline_and_online_and_3_error_reinit() {
    MockElmTransport tp;
    Elm327Client client;
    client.begin(tp);

    // Offline clear -> immediate ack fail
    tp.connected = false;
    client.update(10);
    client.requestClearDtc();
    client.update(20);
    ObdAckMsg ack{};
    TEST_ASSERT_TRUE(client.consumeAckEvent(ack));
    TEST_ASSERT_EQUAL_STRING("clear_dtc", ack.op);
    TEST_ASSERT_FALSE(ack.ok);

    // Bring online and init
    tp.connected = true;
    uint32_t t = 50;
    client.update(t);
    const char* initReplies[] = {
        "ELM327 v1.5\r>", "OK\r>", "OK\r>", "OK\r>", "OK\r>", "OK\r>",
        "41 00 BE 3F A8 10\r>", "AUTO\r>",
        "41 01 00 00 00 00\r>", "43 00\r>", "47 00\r>"
    };
    for (const char* r : initReplies) {
        t += 20;
        tp.pushRx(r);
        client.update(t);
    }
    ObdDtcMsg dtc{};
    client.consumeDtcEvent(dtc);

    // Online clear -> finishes in-flight PID poll, then sends 04, waits 400 ms, re-polls 0101/03/07
    client.requestClearDtc();
    tp.pushRx("41 0C 10 00\r>");
    t += 20;
    client.update(t);
    TEST_ASSERT_EQUAL_STRING("04", tp.txLog.back().c_str());
    t += 20;
    tp.pushRx("44\r>");
    client.update(t);
    t += 450;
    client.update(t);  // exits 400 ms settle -> starts DTC rescan
    tp.pushRx("41 01 00 00 00 00\r>");
    t += 20;
    client.update(t);
    tp.pushRx("43 00\r>");
    t += 20;
    client.update(t);
    tp.pushRx("47 00\r>");
    t += 20;
    client.update(t);
    TEST_ASSERT_TRUE(client.consumeAckEvent(ack));
    TEST_ASSERT_TRUE(ack.ok);

    // 3 consecutive CAN ERRORs -> re-init ATZ
    for (int i = 0; i < 3; ++i) {
        t += 20;
        tp.pushRx("CAN ERROR\r>");
        client.update(t);
    }
    t += 20;
    client.update(t);
    TEST_ASSERT_EQUAL(ElmState::Init, client.state());
    TEST_ASSERT_EQUAL_STRING("ATZ", tp.txLog.back().c_str());
}

void test_elm_ignition_off_probe_does_not_wedge_and_clear_zeroes_dtcs() {
    MockElmTransport tp;
    Elm327Client client;
    client.begin(tp);
    uint32_t t = 100;
    client.update(t);

    // ATZ..ATSP0 succeed, then 0100 returns UNABLE TO CONNECT (ignition OFF)
    const char* preProbe[] = {"ELM327 v1.5\r>", "OK\r>", "OK\r>", "OK\r>", "OK\r>", "OK\r>"};
    for (const char* r : preProbe) {
        t += 20;
        tp.pushRx(r);
        client.update(t);
    }
    // First UNABLE TO CONNECT during Probe0100 -> must NOT wedge in ReadyIdle!
    t += 20;
    tp.pushRx("UNABLE TO CONNECT\r>");
    client.update(t);
    TEST_ASSERT_EQUAL_STRING("0100", tp.txLog.back().c_str());

    // Now ignition turns ON -> 0100 succeeds and reaches Ready with 1 DTC (P0174)
    t += 20;
    tp.pushRx("41 00 BE 3F A8 13\r>");
    client.update(t);
    t += 20;
    tp.pushRx("41 20 80 00 00 00\r>");
    client.update(t);
    t += 20;
    tp.pushRx("AUTO\r>");
    client.update(t);
    TEST_ASSERT_EQUAL(ElmState::Ready, client.state());

    // Initial DTC scan finds P0174 + MIL ON
    t += 20; tp.pushRx("41 01 81 00 00 00\r>"); client.update(t);
    t += 20; tp.pushRx("0: 43 01 01 74 00 00\r>"); client.update(t);
    t += 20; tp.pushRx("47 00\r>"); client.update(t);
    ObdDtcMsg dtc{};
    TEST_ASSERT_TRUE(client.consumeDtcEvent(dtc));
    TEST_ASSERT_EQUAL_UINT8(1, dtc.count);
    TEST_ASSERT_TRUE(dtc.mil);

    // Clear DTCs -> post-clear 03 returns 43 00 -> dtc.count MUST be 0 and mil false!
    client.requestClearDtc();
    tp.pushRx("41 0C 10 00\r>");
    t += 20;
    client.update(t);
    t += 20; tp.pushRx("44\r>"); client.update(t);
    t += 450; client.update(t);
    t += 20; tp.pushRx("41 01 00 00 00 00\r>"); client.update(t);
    t += 20; tp.pushRx("43 00\r>"); client.update(t);
    t += 20; tp.pushRx("47 00\r>"); client.update(t);
    TEST_ASSERT_TRUE(client.consumeDtcEvent(dtc));
    TEST_ASSERT_EQUAL_UINT8(0, dtc.count);
    TEST_ASSERT_FALSE(dtc.mil);
}

void test_parser_legacy_multiline_iso9141_mode03() {
    const char* rawLegacy = "43 01 74 03 00 04 20\r43 01 71 00 00 00 00\r>";
    uint8_t bytes[64]{};
    size_t len = 0;
    bool isCan = false;
    TEST_ASSERT_EQUAL(ElmParseStatus::Ok,
                      Elm327Parser::sanitizeAndExtractBytes(rawLegacy, bytes, sizeof(bytes), len, isCan));
    TEST_ASSERT_FALSE(isCan);
    // Repeated 0x43 on line 2 should be stripped -> 1 + 6 + 6 = 13 bytes
    TEST_ASSERT_EQUAL_UINT32(13, static_cast<uint32_t>(len));
    TEST_ASSERT_EQUAL_HEX8(0x43, bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x01, bytes[1]);
    TEST_ASSERT_EQUAL_HEX8(0x74, bytes[2]);
    TEST_ASSERT_EQUAL_HEX8(0x01, bytes[7]);
    TEST_ASSERT_EQUAL_HEX8(0x71, bytes[8]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parser_clone_quirks_and_isotp_multiframe);
    RUN_TEST(test_elm_client_init_clone_quirks_and_1_to_4_companion_poll);
    RUN_TEST(test_elm_client_clear_dtc_offline_and_online_and_3_error_reinit);
    RUN_TEST(test_elm_ignition_off_probe_does_not_wedge_and_clear_zeroes_dtcs);
    RUN_TEST(test_parser_legacy_multiline_iso9141_mode03);
    return UNITY_END();
}
