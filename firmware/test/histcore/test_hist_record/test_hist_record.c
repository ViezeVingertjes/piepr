#include <string.h>

#include <unity.h>

#include "crc16.h"
#include "hist_record.h"
#include "hist_time.h"

void setUp(void) {}
void tearDown(void) {}

#define NUM(v) { (v), true }

/* 2026-12-04 15:00, winter time */
#define FRIDAY_1500 (9834u * 1440 + 900)

static const hist_record_t KNOWN = {
    .minute = FRIDAY_1500,
    .summer = false,
    .gas_age = 12,
    .delivered_wh = { NUM(4821377), NUM(3907142) },
    .returned_wh = { NUM(0), NUM(0) },
    .gas_l = NUM(2218934),
    .lowest_w = NUM(68),
    .peak_w = NUM(1840),
    .new_series = false,
    .meter = 0xA5,
};

static void assert_num_equal(p1_num_t expected, p1_num_t actual)
{
    TEST_ASSERT_EQUAL(expected.present, actual.present);
    TEST_ASSERT_EQUAL_UINT32(expected.present ? expected.value : 0, actual.value);
}

static void assert_record_equal(const hist_record_t *expected, const hist_record_t *actual)
{
    TEST_ASSERT_EQUAL_UINT32(expected->minute, actual->minute);
    TEST_ASSERT_EQUAL(expected->summer, actual->summer);
    TEST_ASSERT_EQUAL(expected->gas_age, actual->gas_age);
    for (int i = 0; i < 2; i++) {
        assert_num_equal(expected->delivered_wh[i], actual->delivered_wh[i]);
        assert_num_equal(expected->returned_wh[i], actual->returned_wh[i]);
    }
    assert_num_equal(expected->gas_l, actual->gas_l);
    assert_num_equal(expected->lowest_w, actual->lowest_w);
    assert_num_equal(expected->peak_w, actual->peak_w);
    TEST_ASSERT_EQUAL(expected->new_series, actual->new_series);
    TEST_ASSERT_EQUAL_UINT8(expected->meter, actual->meter);
}

static void assert_round_trip(const hist_record_t *r)
{
    uint8_t bytes[HIST_RECORD_SIZE];
    hist_record_t back;
    hist_record_pack(r, bytes);
    TEST_ASSERT_EQUAL(HIST_SLOT_RECORD, hist_record_unpack(bytes, &back));
    assert_record_equal(r, &back);
}

void test_the_bytes_are_the_layout(void)
{
    static const uint8_t EXPECTED[30] = {
        0xC4, 0x17, 0xD8, 0xC0,                         /* minute 0x0D817C4, winter, gas age 12 */
        0x81, 0x91, 0x49, 0x00,                         /* 4821377 */
        0x46, 0x9E, 0x3B, 0x00,                         /* 3907142 */
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* returned */
        0xB6, 0xDB, 0x21, 0x00,                         /* 2218934 */
        0x44, 0x00, 0x30, 0x07,                         /* 68, 1840 */
        0x7F, 0xA5,
    };
    uint8_t bytes[HIST_RECORD_SIZE];
    hist_record_pack(&KNOWN, bytes);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(EXPECTED, bytes, sizeof(EXPECTED));
    unsigned crc = crc16_arc(bytes, 30) ^ 0x5049u;
    TEST_ASSERT_EQUAL_HEX8(crc & 0xFF, bytes[30]);
    TEST_ASSERT_EQUAL_HEX8(crc >> 8, bytes[31]);
}

void test_every_field_comes_back(void)
{
    assert_round_trip(&KNOWN);

    hist_record_t smallest = { .delivered_wh = { NUM(0) } };
    assert_round_trip(&smallest);

    hist_record_t largest = {
        .minute = HIST_TIME_END - 1,
        .summer = true,
        .gas_age = HIST_GAS_AGE_UNKNOWN,
        .delivered_wh = { NUM(UINT32_MAX), NUM(UINT32_MAX) },
        .returned_wh = { NUM(UINT32_MAX), NUM(UINT32_MAX) },
        .gas_l = NUM(UINT32_MAX),
        .lowest_w = NUM(HIST_POWER_MAX),
        .peak_w = NUM(HIST_POWER_MAX),
        .new_series = true,
        .meter = 0xFF,
    };
    assert_round_trip(&largest);
}

void test_each_value_can_be_missing_by_itself(void)
{
    for (int missing = 0; missing < 7; missing++) {
        hist_record_t r = KNOWN;
        p1_num_t *all[7] = { &r.delivered_wh[0], &r.delivered_wh[1], &r.returned_wh[0],
                             &r.returned_wh[1],  &r.gas_l,           &r.lowest_w,
                             &r.peak_w };
        *all[missing] = (p1_num_t){ 123, false }; /* its value doesn't reach the flash */
        assert_round_trip(&r);
    }
}

void test_power_stops_at_what_fits(void)
{
    hist_record_t r = KNOWN, back;
    uint8_t bytes[HIST_RECORD_SIZE];
    r.peak_w = (p1_num_t){ 70000, true };
    r.lowest_w = (p1_num_t){ UINT32_MAX, true };
    hist_record_pack(&r, bytes);
    TEST_ASSERT_EQUAL(HIST_SLOT_RECORD, hist_record_unpack(bytes, &back));
    TEST_ASSERT_EQUAL_UINT32(65535, back.peak_w.value);
    TEST_ASSERT_EQUAL_UINT32(65535, back.lowest_w.value);
}

void test_erased_flash_is_an_empty_slot(void)
{
    uint8_t bytes[HIST_RECORD_SIZE];
    hist_record_t r;
    memset(bytes, 0xFF, sizeof(bytes));
    TEST_ASSERT_EQUAL(HIST_SLOT_EMPTY, hist_record_unpack(bytes, &r));
}

void test_all_zeros_is_not_a_record(void)
{
    uint8_t bytes[HIST_RECORD_SIZE] = { 0 };
    hist_record_t r;
    TEST_ASSERT_EQUAL(HIST_SLOT_DAMAGED, hist_record_unpack(bytes, &r));
}

void test_any_flipped_bit_is_damage(void)
{
    uint8_t good[HIST_RECORD_SIZE];
    hist_record_pack(&KNOWN, good);
    for (size_t bit = 0; bit < HIST_RECORD_SIZE * 8; bit++) {
        uint8_t bytes[HIST_RECORD_SIZE];
        hist_record_t r;
        memcpy(bytes, good, sizeof(bytes));
        bytes[bit / 8] ^= (uint8_t)(1u << (bit % 8));
        TEST_ASSERT_EQUAL(HIST_SLOT_DAMAGED, hist_record_unpack(bytes, &r));
    }
}

void test_a_half_written_record_is_damage(void)
{
    /* Flash clears bits; a write that stopped left the rest as ones. */
    uint8_t good[HIST_RECORD_SIZE];
    hist_record_pack(&KNOWN, good);
    for (size_t written = 1; written < HIST_RECORD_SIZE; written++) {
        uint8_t bytes[HIST_RECORD_SIZE];
        hist_record_t r;
        memset(bytes, 0xFF, sizeof(bytes));
        memcpy(bytes, good, written);
        TEST_ASSERT_EQUAL(HIST_SLOT_DAMAGED, hist_record_unpack(bytes, &r));
    }
}

void test_without_a_counter_it_is_not_a_record(void)
{
    hist_record_t r = { .minute = FRIDAY_1500, .lowest_w = NUM(1), .peak_w = NUM(2) }, back;
    uint8_t bytes[HIST_RECORD_SIZE];
    hist_record_pack(&r, bytes);
    TEST_ASSERT_EQUAL(HIST_SLOT_DAMAGED, hist_record_unpack(bytes, &back));
}

void test_a_time_past_2099_is_not_a_record(void)
{
    hist_record_t r = KNOWN, back;
    uint8_t bytes[HIST_RECORD_SIZE];
    r.minute = HIST_TIME_END;
    hist_record_pack(&r, bytes);
    TEST_ASSERT_EQUAL(HIST_SLOT_DAMAGED, hist_record_unpack(bytes, &back));
}

void test_the_meter_byte_tells_meters_apart(void)
{
    const p1_num_t none = { 0, false }, one = NUM(0x1234), other = NUM(0x1235);
    uint8_t a = hist_record_meter("ISK5\\2M550T-1013", one);
    TEST_ASSERT_EQUAL_UINT8(a, hist_record_meter("ISK5\\2M550T-1013", one));
    TEST_ASSERT_NOT_EQUAL(a, hist_record_meter("ISK5\\2M550T-1013", other));
    TEST_ASSERT_NOT_EQUAL(a, hist_record_meter("ISK5\\2M550T-1013", none));
    TEST_ASSERT_NOT_EQUAL(a, hist_record_meter("ISK5\\2M550E-1012", one));
    TEST_ASSERT_NOT_EQUAL(hist_record_meter("", none), hist_record_meter("X", none));
}

/* A telegram at 2026-12-04 hh:mm:ss, winter time, with every counter. */
static p1_values_t telegram(unsigned hour, unsigned minute, unsigned second)
{
    p1_values_t v = {
        .time = { 26, 12, 4, (uint8_t)hour, (uint8_t)minute, (uint8_t)second, false, true },
        .delivered_wh = { NUM(100), NUM(200) },
        .returned_wh = { NUM(300), NUM(400) },
        .gas_l = NUM(500),
        .gas_time = { 26, 12, 4, (uint8_t)hour, 0, 0, false, true },
        .power_delivered_w = NUM(412),
    };
    return v;
}

static hist_record_t record_of(const p1_values_t *v)
{
    hist_record_t r;
    TEST_ASSERT_TRUE(hist_record_from_values(v, 0x5A, &r));
    return r;
}

static uint32_t minute_at(unsigned hour, unsigned minute, unsigned second)
{
    p1_values_t v = telegram(hour, minute, second);
    return record_of(&v).minute - 9834u * 1440;
}

void test_a_record_carries_the_telegrams_values(void)
{
    p1_values_t v = telegram(15, 7, 50);
    hist_record_t r = record_of(&v);
    TEST_ASSERT_EQUAL_UINT32(9834u * 1440 + 15 * 60 + 7, r.minute);
    TEST_ASSERT_FALSE(r.summer);
    assert_num_equal((p1_num_t)NUM(100), r.delivered_wh[0]);
    assert_num_equal((p1_num_t)NUM(200), r.delivered_wh[1]);
    assert_num_equal((p1_num_t)NUM(300), r.returned_wh[0]);
    assert_num_equal((p1_num_t)NUM(400), r.returned_wh[1]);
    assert_num_equal((p1_num_t)NUM(500), r.gas_l);
    TEST_ASSERT_FALSE(r.lowest_w.present);
    TEST_ASSERT_FALSE(r.peak_w.present);
    TEST_ASSERT_FALSE(r.new_series);
    TEST_ASSERT_EQUAL_UINT8(0x5A, r.meter);

    v.time.summer = true;
    TEST_ASSERT_TRUE(record_of(&v).summer);
}

void test_a_time_on_the_quarter_was_taken_within_15_seconds(void)
{
    TEST_ASSERT_EQUAL_UINT32(15 * 60, minute_at(15, 0, 0));
    TEST_ASSERT_EQUAL_UINT32(15 * 60, minute_at(15, 0, 14));
    TEST_ASSERT_EQUAL_UINT32(15 * 60 + 1, minute_at(15, 0, 15));
    TEST_ASSERT_EQUAL_UINT32(15 * 60 + 1, minute_at(15, 0, 59));
    TEST_ASSERT_EQUAL_UINT32(15 * 60 + 46, minute_at(15, 45, 30));
    TEST_ASSERT_EQUAL_UINT32(15 * 60 + 7,
                             minute_at(15, 7, 50)); /* other minutes: seconds dropped */
    TEST_ASSERT_EQUAL_UINT32(14 * 60 + 59, minute_at(14, 59, 59));
}

static uint8_t age_of_gas(unsigned hour, unsigned minute, unsigned second, unsigned gas_hour,
                          unsigned gas_minute, unsigned gas_second)
{
    p1_values_t v = telegram(hour, minute, second);
    v.gas_time.hour = (uint8_t)gas_hour;
    v.gas_time.minute = (uint8_t)gas_minute;
    v.gas_time.second = (uint8_t)gas_second;
    return record_of(&v).gas_age;
}

void test_the_age_of_the_gas_reading(void)
{
    TEST_ASSERT_EQUAL(12, age_of_gas(16, 0, 5, 15, 0, 0)); /* DSMR 4, on the hour */
    TEST_ASSERT_EQUAL(1, age_of_gas(16, 0, 5, 15, 55, 0)); /* DSMR 5 */
    TEST_ASSERT_EQUAL(0, age_of_gas(16, 0, 5, 16, 0, 0));
    TEST_ASSERT_EQUAL(0, age_of_gas(16, 0, 20, 16, 0, 0));   /* stamped 16:01 */
    TEST_ASSERT_EQUAL(4, age_of_gas(15, 23, 0, 15, 0, 0));   /* 15:20 back to 15:00 */
    TEST_ASSERT_EQUAL(1, age_of_gas(13, 54, 0, 13, 45, 58)); /* Belgian: not on the minute */
    TEST_ASSERT_EQUAL(1, age_of_gas(13, 51, 0, 13, 48, 58)); /* both rounded down: 13:50, 13:45 */
    TEST_ASSERT_EQUAL(14, age_of_gas(16, 10, 0, 15, 0, 0));
    TEST_ASSERT_EQUAL(HIST_GAS_AGE_UNKNOWN, age_of_gas(16, 20, 0, 15, 0, 0)); /* 80 minutes */
    TEST_ASSERT_EQUAL(HIST_GAS_AGE_UNKNOWN, age_of_gas(16, 0, 0, 3, 0, 0));
    TEST_ASSERT_EQUAL(HIST_GAS_AGE_UNKNOWN, age_of_gas(16, 0, 0, 16, 10, 0)); /* from the future */
}

void test_the_age_of_the_gas_reading_across_the_change_of_the_clock(void)
{
    /* 25 October 2026, 02:05 winter time; the gas reading is of 02:55 summer time */
    p1_values_t v = telegram(2, 5, 0);
    v.time.month = 10;
    v.time.day = 25;
    v.gas_time = (p1_time_t){ 26, 10, 25, 2, 55, 0, true, true };
    TEST_ASSERT_EQUAL(2, record_of(&v).gas_age);
}

void test_gas_without_its_time_or_no_gas(void)
{
    p1_values_t v = telegram(16, 0, 5);
    v.gas_time.present = false;
    TEST_ASSERT_EQUAL(HIST_GAS_AGE_UNKNOWN, record_of(&v).gas_age);
    TEST_ASSERT_TRUE(record_of(&v).gas_l.present);

    v = telegram(16, 0, 5);
    v.gas_l.present = false;
    TEST_ASSERT_EQUAL(HIST_GAS_AGE_UNKNOWN, record_of(&v).gas_age);
    TEST_ASSERT_FALSE(record_of(&v).gas_l.present);
}

void test_no_record_without_a_time_or_a_counter(void)
{
    hist_record_t r;
    p1_values_t v = telegram(15, 0, 0);
    v.time.present = false;
    TEST_ASSERT_FALSE(hist_record_from_values(&v, 0, &r));

    v = telegram(15, 0, 0);
    v.delivered_wh[0].present = v.delivered_wh[1].present = false;
    v.returned_wh[0].present = v.returned_wh[1].present = false;
    v.gas_l.present = false;
    TEST_ASSERT_FALSE(hist_record_from_values(&v, 0, &r)); /* power alone is no counter */

    v.returned_wh[1].present = true;
    TEST_ASSERT_TRUE(hist_record_from_values(&v, 0, &r));
}

void test_the_instant_of_a_record(void)
{
    hist_record_t winter = { .minute = 1000, .summer = false },
                  summer = { .minute = 1000, .summer = true };
    TEST_ASSERT_EQUAL_INT64(940, hist_record_instant(&winter));
    TEST_ASSERT_EQUAL_INT64(880, hist_record_instant(&summer));
}

void test_when_the_gas_reading_was_taken(void)
{
    uint32_t minute;
    p1_values_t v = telegram(16, 3, 5); /* gas of 16:00 */
    hist_record_t r = record_of(&v);
    TEST_ASSERT_TRUE(hist_record_gas_minute(&r, &minute));
    TEST_ASSERT_EQUAL_UINT32(9834u * 1440 + 16 * 60, minute);

    v = telegram(16, 0, 5);
    v.gas_time.hour = 15; /* DSMR 4: an hour behind */
    r = record_of(&v);
    TEST_ASSERT_TRUE(hist_record_gas_minute(&r, &minute));
    TEST_ASSERT_EQUAL_UINT32(9834u * 1440 + 15 * 60, minute);

    v = telegram(16, 0, 20); /* stamped 16:01: counted from 16:00 */
    v.gas_time.hour = 15;
    v.gas_time.minute = 55;
    r = record_of(&v);
    TEST_ASSERT_TRUE(hist_record_gas_minute(&r, &minute));
    TEST_ASSERT_EQUAL_UINT32(9834u * 1440 + 15 * 60 + 55, minute);

    r.gas_age = HIST_GAS_AGE_UNKNOWN;
    TEST_ASSERT_FALSE(hist_record_gas_minute(&r, &minute));
    r.gas_age = 1;
    r.gas_l.present = false;
    TEST_ASSERT_FALSE(hist_record_gas_minute(&r, &minute));
    r = (hist_record_t){ .minute = 7, .gas_age = 2, .gas_l = NUM(1) }; /* before 2000 */
    TEST_ASSERT_FALSE(hist_record_gas_minute(&r, &minute));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_bytes_are_the_layout);
    RUN_TEST(test_every_field_comes_back);
    RUN_TEST(test_each_value_can_be_missing_by_itself);
    RUN_TEST(test_power_stops_at_what_fits);
    RUN_TEST(test_erased_flash_is_an_empty_slot);
    RUN_TEST(test_all_zeros_is_not_a_record);
    RUN_TEST(test_any_flipped_bit_is_damage);
    RUN_TEST(test_a_half_written_record_is_damage);
    RUN_TEST(test_without_a_counter_it_is_not_a_record);
    RUN_TEST(test_a_time_past_2099_is_not_a_record);
    RUN_TEST(test_the_meter_byte_tells_meters_apart);
    RUN_TEST(test_a_record_carries_the_telegrams_values);
    RUN_TEST(test_a_time_on_the_quarter_was_taken_within_15_seconds);
    RUN_TEST(test_the_age_of_the_gas_reading);
    RUN_TEST(test_the_age_of_the_gas_reading_across_the_change_of_the_clock);
    RUN_TEST(test_gas_without_its_time_or_no_gas);
    RUN_TEST(test_no_record_without_a_time_or_a_counter);
    RUN_TEST(test_the_instant_of_a_record);
    RUN_TEST(test_when_the_gas_reading_was_taken);
    return UNITY_END();
}
