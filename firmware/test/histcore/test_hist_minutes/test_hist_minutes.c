#include <string.h>

#include <unity.h>

#include "hist_minutes.h"
#include "hist_time.h"

static hist_minutes_t s_minutes;
static hist_minute_t s_out[HIST_MINUTES];

void setUp(void)
{
    memset(&s_minutes, 0, sizeof(s_minutes));
}
void tearDown(void) {}

#define DAY_START (9834u * 1440) /* 2026-12-04 00:00 */

/* A telegram at hh:mm:ss on 4 December 2026 (hours past 23 run into the next days). */
static p1_values_t telegram(unsigned hour, unsigned minute, unsigned second, uint32_t delivered_w,
                            uint32_t returned_w)
{
    p1_values_t v = { .power_delivered_w = { delivered_w, true },
                      .power_returned_w = { returned_w, true } };
    hist_time_civil(DAY_START + hour * 60 + minute, &v.time);
    v.time.second = (uint8_t)second;
    return v;
}

static void add(unsigned hour, unsigned minute, unsigned second, uint32_t delivered_w,
                uint32_t returned_w)
{
    const p1_values_t v = telegram(hour, minute, second, delivered_w, returned_w);
    hist_minutes_add(&s_minutes, &v);
}

static size_t get(void)
{
    return hist_minutes_get(&s_minutes, s_out);
}

static void assert_minute(size_t i, unsigned hour, unsigned minute, unsigned delivered_w,
                          unsigned returned_w)
{
    TEST_ASSERT_EQUAL_UINT32(DAY_START + hour * 60 + minute, s_out[i].minute);
    TEST_ASSERT_EQUAL_UINT16(delivered_w, s_out[i].delivered_w);
    TEST_ASSERT_EQUAL_UINT16(returned_w, s_out[i].returned_w);
}

void test_nothing_yet(void)
{
    TEST_ASSERT_EQUAL(0, get());
}

void test_a_minute_is_the_mean_of_its_telegrams(void)
{
    for (unsigned i = 0; i < 6; i++) {
        add(15, 31, 5 + 10 * i, 400 + 10 * i, 30 * i);
    }
    TEST_ASSERT_EQUAL(0, get()); /* the minute that is running isn't given */
    add(15, 32, 5, 9000, 9000);
    TEST_ASSERT_EQUAL(1, get());
    assert_minute(0, 15, 31, 425, 75);
    TEST_ASSERT_FALSE(s_out[0].summer);
}

void test_the_mean_is_rounded(void)
{
    add(15, 31, 0, 400, 1);
    add(15, 31, 10, 401, 1);
    add(15, 31, 20, 401, 2);
    add(15, 32, 0, 0, 0);
    TEST_ASSERT_EQUAL(1, get());
    assert_minute(0, 15, 31, 401, 1); /* 400.67 and 1.33 */
}

void test_a_value_the_meter_doesnt_send_is_nothing_sent(void)
{
    p1_values_t v = telegram(15, 31, 0, 600, 100);
    hist_minutes_add(&s_minutes, &v);
    v = telegram(15, 31, 10, 600, 100);
    v.power_delivered_w.present = false;
    v.power_returned_w.present = false;
    hist_minutes_add(&s_minutes, &v);
    add(15, 32, 0, 0, 0);
    TEST_ASSERT_EQUAL(1, get());
    assert_minute(0, 15, 31, 300, 50);
}

void test_a_telegram_without_a_time_is_not_looked_at(void)
{
    add(15, 31, 0, 400, 0);
    p1_values_t v = telegram(15, 31, 10, 4000, 0);
    v.time.present = false;
    hist_minutes_add(&s_minutes, &v);
    add(15, 32, 0, 0, 0);
    TEST_ASSERT_EQUAL(1, get());
    assert_minute(0, 15, 31, 400, 0);
}

void test_the_last_sixty_minutes_oldest_first(void)
{
    for (unsigned i = 0; i <= 61; i++) { /* 62 minutes started: 61 finished */
        add(10, i, 0, 100 + i, 0);
    }
    TEST_ASSERT_EQUAL(60, get());
    assert_minute(0, 10, 1, 101, 0);
    assert_minute(59, 10, 60, 160, 0);
}

void test_a_minute_without_telegrams_is_missing(void)
{
    add(15, 31, 0, 100, 0);
    add(15, 33, 0, 300, 0);
    add(15, 34, 0, 400, 0);
    TEST_ASSERT_EQUAL(2, get());
    assert_minute(0, 15, 31, 100, 0);
    assert_minute(1, 15, 33, 300, 0);
}

void test_power_stops_at_what_fits(void)
{
    add(15, 31, 0, 70000, 4000000000u);
    add(15, 31, 1, 70000, 4000000000u);
    add(15, 32, 0, 0, 0);
    TEST_ASSERT_EQUAL(1, get());
    assert_minute(0, 15, 31, 65535, 65535);
}

void test_a_clock_that_goes_back_empties_them(void)
{
    add(15, 31, 0, 100, 0);
    add(15, 32, 0, 200, 0);
    add(15, 33, 0, 300, 0);
    TEST_ASSERT_EQUAL(2, get());
    add(15, 32, 30, 400, 0);
    TEST_ASSERT_EQUAL(0, get());
    add(15, 33, 0, 500, 0);
    TEST_ASSERT_EQUAL(1, get());
    assert_minute(0, 15, 32, 400, 0);
}

void test_a_clock_that_leaps_ahead_empties_them(void)
{
    add(15, 31, 0, 100, 0);
    add(15, 32, 0, 200, 0);
    add(16, 32, 0, 300, 0); /* an hour on: they still belong together */
    TEST_ASSERT_EQUAL(2, get());
    add(17, 33, 0, 400, 0); /* an hour and a minute */
    TEST_ASSERT_EQUAL(0, get());
}

void test_the_night_the_clock_goes_back_is_not_a_clock_going_back(void)
{
    /* 25 October 2026: 02:59 summer time is followed by 02:00 winter time. */
    p1_values_t v = { .time = { 26, 10, 25, 2, 58, 0, true, true },
                      .power_delivered_w = { 100, true } };
    hist_minutes_add(&s_minutes, &v);
    v.time.minute = 59;
    hist_minutes_add(&s_minutes, &v);
    v.time = (p1_time_t){ 26, 10, 25, 2, 0, 0, false, true };
    hist_minutes_add(&s_minutes, &v);
    v.time.minute = 1;
    hist_minutes_add(&s_minutes, &v);
    TEST_ASSERT_EQUAL(3, get());
    TEST_ASSERT_TRUE(s_out[0].summer);
    TEST_ASSERT_TRUE(s_out[1].summer);
    TEST_ASSERT_FALSE(s_out[2].summer);
    TEST_ASSERT_EQUAL_UINT32(s_out[1].minute - 59, s_out[2].minute);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_nothing_yet);
    RUN_TEST(test_a_minute_is_the_mean_of_its_telegrams);
    RUN_TEST(test_the_mean_is_rounded);
    RUN_TEST(test_a_value_the_meter_doesnt_send_is_nothing_sent);
    RUN_TEST(test_a_telegram_without_a_time_is_not_looked_at);
    RUN_TEST(test_the_last_sixty_minutes_oldest_first);
    RUN_TEST(test_a_minute_without_telegrams_is_missing);
    RUN_TEST(test_power_stops_at_what_fits);
    RUN_TEST(test_a_clock_that_goes_back_empties_them);
    RUN_TEST(test_a_clock_that_leaps_ahead_empties_them);
    RUN_TEST(test_the_night_the_clock_goes_back_is_not_a_clock_going_back);
    return UNITY_END();
}
