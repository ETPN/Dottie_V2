#include <unity.h>

#include <cstring>

#include "DtcDecoder.h"
#include "DtcLookup.h"

void setUp() {}
void tearDown() {}

void test_dtc_table_within_160kb_budget() {
    TEST_ASSERT_TRUE(DtcLookup::tableSizeBytes() <= 163840u);
    TEST_ASSERT_TRUE(DtcLookup::tableSizeBytes() > 10000u);
}

void test_pack_and_unpack_sae_codes() {
    uint16_t packed = 0;
    char out[6]{};

    TEST_ASSERT_TRUE(DtcLookup::packCode("P0174", packed));
    TEST_ASSERT_EQUAL_HEX16(0x0174u, packed);
    DtcLookup::unpackCode(packed, out);
    TEST_ASSERT_EQUAL_STRING("P0174", out);

    TEST_ASSERT_TRUE(DtcLookup::packCode("C0035", packed));
    DtcLookup::unpackCode(packed, out);
    TEST_ASSERT_EQUAL_STRING("C0035", out);

    TEST_ASSERT_TRUE(DtcLookup::packCode("B0100", packed));
    DtcLookup::unpackCode(packed, out);
    TEST_ASSERT_EQUAL_STRING("B0100", out);

    TEST_ASSERT_TRUE(DtcLookup::packCode("U0100", packed));
    DtcLookup::unpackCode(packed, out);
    TEST_ASSERT_EQUAL_STRING("U0100", out);
}

void test_lookup_exact_generic_and_manufacturer_fallbacks() {
    uint16_t packed = 0;
    char desc[81]{};

    TEST_ASSERT_TRUE(DtcLookup::packCode("P0174", packed));
    TEST_ASSERT_TRUE(DtcLookup::lookupDescription(packed, desc, sizeof(desc)));
    TEST_ASSERT_EQUAL_STRING("System Too Lean (Bank 2)", desc);

    TEST_ASSERT_TRUE(DtcLookup::packCode("P0300", packed));
    TEST_ASSERT_TRUE(DtcLookup::lookupDescription(packed, desc, sizeof(desc)));
    TEST_ASSERT_EQUAL_STRING("Random/Multiple Cylinder Misfire Detected", desc);

    TEST_ASSERT_TRUE(DtcLookup::packCode("P1456", packed));
    TEST_ASSERT_FALSE(DtcLookup::lookupDescription(packed, desc, sizeof(desc)));
    TEST_ASSERT_EQUAL_STRING("Manufacturer Powertrain Code", desc);

    TEST_ASSERT_TRUE(DtcLookup::packCode("C1234", packed));
    TEST_ASSERT_FALSE(DtcLookup::lookupDescription(packed, desc, sizeof(desc)));
    TEST_ASSERT_EQUAL_STRING("Manufacturer Chassis Code", desc);

    TEST_ASSERT_TRUE(DtcLookup::packCode("B1234", packed));
    TEST_ASSERT_FALSE(DtcLookup::lookupDescription(packed, desc, sizeof(desc)));
    TEST_ASSERT_EQUAL_STRING("Manufacturer Body Code", desc);

    TEST_ASSERT_TRUE(DtcLookup::packCode("U1234", packed));
    TEST_ASSERT_FALSE(DtcLookup::lookupDescription(packed, desc, sizeof(desc)));
    TEST_ASSERT_EQUAL_STRING("Manufacturer Network Code", desc);
}

void test_dtc_decoder_can_and_non_can_and_dedup_c_over_p() {
    // CAN count-prefixed Mode 03 response: 43 <count=03> 01 74 03 00 00 00
    const uint8_t canBytes[] = {0x43, 0x03, 0x01, 0x74, 0x03, 0x00, 0x00, 0x00};
    uint16_t confirmed[8]{};
    const size_t cCount = DtcDecoder::parseModeBytes(0x43, canBytes, sizeof(canBytes), true, confirmed, 8);
    TEST_ASSERT_EQUAL_UINT32(2, static_cast<uint32_t>(cCount));
    TEST_ASSERT_EQUAL_HEX16(0x0174u, confirmed[0]);
    TEST_ASSERT_EQUAL_HEX16(0x0300u, confirmed[1]);

    // Non-CAN padded Mode 07 response: 47 01 74 01 71 00 00
    const uint8_t nonCanBytes[] = {0x47, 0x01, 0x74, 0x01, 0x71, 0x00, 0x00};
    uint16_t pending[8]{};
    const size_t pCount = DtcDecoder::parseModeBytes(0x47, nonCanBytes, sizeof(nonCanBytes), false, pending, 8);
    TEST_ASSERT_EQUAL_UINT32(2, static_cast<uint32_t>(pCount));
    TEST_ASSERT_EQUAL_HEX16(0x0174u, pending[0]);
    TEST_ASSERT_EQUAL_HEX16(0x0171u, pending[1]);

    // Merge: P0174 appears in both -> must appear once with status 'C'
    ObdDtcEntry merged[ObdDtcMsg::kMaxDtcs]{};
    uint16_t total = 0;
    const size_t mCount = DtcDecoder::mergeConfirmedAndPending(
        confirmed, cCount, pending, pCount, merged, ObdDtcMsg::kMaxDtcs, total);
    TEST_ASSERT_EQUAL_UINT32(3, static_cast<uint32_t>(mCount));
    TEST_ASSERT_EQUAL_UINT16(3, total);
    TEST_ASSERT_EQUAL_STRING("P0174", merged[0].code);
    TEST_ASSERT_EQUAL_CHAR('C', merged[0].status);
    TEST_ASSERT_EQUAL_STRING("System Too Lean (Bank 2)", merged[0].desc);
    TEST_ASSERT_EQUAL_STRING("P0300", merged[1].code);
    TEST_ASSERT_EQUAL_CHAR('C', merged[1].status);
    TEST_ASSERT_EQUAL_STRING("P0171", merged[2].code);
    TEST_ASSERT_EQUAL_CHAR('P', merged[2].status);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_dtc_table_within_160kb_budget);
    RUN_TEST(test_pack_and_unpack_sae_codes);
    RUN_TEST(test_lookup_exact_generic_and_manufacturer_fallbacks);
    RUN_TEST(test_dtc_decoder_can_and_non_can_and_dedup_c_over_p);
    return UNITY_END();
}
