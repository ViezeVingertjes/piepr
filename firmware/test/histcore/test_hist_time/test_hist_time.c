#include <unity.h>

#include "hist_time.h"

void setUp(void) {}
void tearDown(void) {}

static uint32_t minutes(unsigned year, unsigned month, unsigned day, unsigned hour, unsigned minute)
{
    const p1_time_t t = { .year = (uint8_t)year,
                          .month = (uint8_t)month,
                          .day = (uint8_t)day,
                          .hour = (uint8_t)hour,
                          .minute = (uint8_t)minute,
                          .second = 59, /* dropped */
                          .present = true };
    return hist_time_minutes(&t);
}

static void assert_civil(uint32_t m, unsigned year, unsigned month, unsigned day, unsigned hour,
                         unsigned minute)
{
    p1_time_t t;
    hist_time_civil(m, &t);
    TEST_ASSERT_TRUE(t.present);
    TEST_ASSERT_EQUAL(year, t.year);
    TEST_ASSERT_EQUAL(month, t.month);
    TEST_ASSERT_EQUAL(day, t.day);
    TEST_ASSERT_EQUAL(hour, t.hour);
    TEST_ASSERT_EQUAL(minute, t.minute);
    TEST_ASSERT_EQUAL(0, t.second);
}

void test_counts_from_the_start_of_2000(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, minutes(0, 1, 1, 0, 0));
    TEST_ASSERT_EQUAL_UINT32(61, minutes(0, 1, 1, 1, 1));
    TEST_ASSERT_EQUAL_UINT32(1440, minutes(0, 1, 2, 0, 0));
}

void test_a_known_moment(void)
{
    /* 9834 days after 2000-01-01, at 15:00 */
    TEST_ASSERT_EQUAL_UINT32(9834u * 1440 + 900, minutes(26, 12, 4, 15, 0));
    assert_civil(9834u * 1440 + 900, 26, 12, 4, 15, 0);
}

void test_leap_years(void)
{
    TEST_ASSERT_EQUAL_UINT32(1440, minutes(0, 3, 1, 0, 0) - minutes(0, 2, 29, 0, 0));
    TEST_ASSERT_EQUAL_UINT32(1440, minutes(28, 3, 1, 0, 0) - minutes(28, 2, 29, 0, 0));
    TEST_ASSERT_EQUAL_UINT32(1440, minutes(27, 3, 1, 0, 0) - minutes(27, 2, 28, 0, 0));
    assert_civil(minutes(28, 2, 29, 23, 59), 28, 2, 29, 23, 59);
    assert_civil(minutes(28, 2, 29, 23, 59) + 1, 28, 3, 1, 0, 0);
    assert_civil(minutes(27, 2, 28, 23, 59) + 1, 27, 3, 1, 0, 0);
}

void test_every_day_of_the_century_comes_back(void)
{
    uint32_t m = 0;
    static const unsigned DAYS[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    for (unsigned year = 0; year < 100; year++) {
        for (unsigned month = 1; month <= 12; month++) {
            unsigned days = DAYS[month - 1] + (month == 2 && year % 4 == 0 ? 1 : 0);
            for (unsigned day = 1; day <= days; day++) {
                TEST_ASSERT_EQUAL_UINT32(m, minutes(year, month, day, 0, 0));
                assert_civil(m + 754, year, month, day, 12, 34);
                m += 1440;
            }
        }
    }
    TEST_ASSERT_EQUAL_UINT32(HIST_TIME_END, m);
}

void test_the_last_minute_fits_27_bits(void)
{
    TEST_ASSERT_EQUAL_UINT32(HIST_TIME_END - 1, minutes(99, 12, 31, 23, 59));
    TEST_ASSERT_TRUE(HIST_TIME_END < (1u << 27));
}

void test_summer_time_is_an_hour_earlier_than_the_same_time_in_winter(void)
{
    uint32_t half_past_two = minutes(26, 10, 25, 2, 30);
    TEST_ASSERT_EQUAL_INT64(60, hist_time_instant(half_past_two, false) -
                                    hist_time_instant(half_past_two, true));
    /* 02:59 summer time is followed by 02:00 winter time */
    TEST_ASSERT_EQUAL_INT64(1, hist_time_instant(minutes(26, 10, 25, 2, 0), false) -
                                   hist_time_instant(minutes(26, 10, 25, 2, 59), true));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_counts_from_the_start_of_2000);
    RUN_TEST(test_a_known_moment);
    RUN_TEST(test_leap_years);
    RUN_TEST(test_every_day_of_the_century_comes_back);
    RUN_TEST(test_the_last_minute_fits_27_bits);
    RUN_TEST(test_summer_time_is_an_hour_earlier_than_the_same_time_in_winter);
    return UNITY_END();
}
