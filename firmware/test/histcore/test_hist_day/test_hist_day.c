#include <unity.h>

#include "hist_day.h"

void setUp(void) {}
void tearDown(void) {}

#define DAY     9834u /* 2026-12-04 */
#define OCT_25  9794u /* 2026-10-25: the clock goes back at 03:00 summer time */
#define QUARTER 15u

static hist_day_t s_day;
static uint32_t s_used, s_returned; /* the counters as they stand */

static void start(uint32_t day)
{
    hist_day_init(&s_day, day);
    s_used = 5000000;
    s_returned = 700000;
}

/* A record at `minute` of `day` after `used` Wh more was delivered and `returned`
 * Wh more returned. */
static hist_record_t record(uint32_t day, uint32_t minute, uint32_t used, uint32_t returned)
{
    s_used += used;
    s_returned += returned;
    return (hist_record_t){ .minute = day * 1440 + minute,
                            .delivered_wh = { { s_used, true } },
                            .returned_wh = { { s_returned, true } } };
}

static void add(uint32_t day, uint32_t minute, uint32_t used, uint32_t returned)
{
    const hist_record_t r = record(day, minute, used, returned);
    hist_day_add(&s_day, &r);
}

/* Quarter records from `from` up to and including `to`, `used` Wh in each. */
static void quarters(uint32_t from, uint32_t to, uint32_t used)
{
    for (uint32_t minute = from; minute <= to; minute += QUARTER) {
        add(DAY, minute, used, 0);
    }
}

static void assert_figures(int lowest, int peak) /* -1: absent */
{
    TEST_ASSERT_EQUAL(lowest >= 0, s_day.lowest_w.present);
    TEST_ASSERT_EQUAL(peak >= 0, s_day.peak_w.present);
    if (lowest >= 0) {
        TEST_ASSERT_EQUAL_UINT32(lowest, s_day.lowest_w.value);
    }
    if (peak >= 0) {
        TEST_ASSERT_EQUAL_UINT32(peak, s_day.peak_w.value);
    }
}

void test_a_day_of_even_quarters(void)
{
    start(DAY);
    quarters(0, 1440, 25);
    assert_figures(100, 100);
}

void test_the_peak_is_the_highest_quarter(void)
{
    start(DAY);
    quarters(0, 17 * 60, 25);
    add(DAY, 17 * 60 + 15, 500, 0);
    quarters(17 * 60 + 30, 1440, 25);
    assert_figures(100, 2000);
}

void test_standby_is_the_lowest_quarter_of_the_night(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 20, 0); /* ends 00:15: 80 W */
    quarters(30, 285, 25);
    add(DAY, 300, 15, 0); /* ends 05:00: 60 W */
    add(DAY, 315, 5, 0);  /* ends 05:15: 20 W, but the night is over */
    quarters(330, 1440, 25);
    assert_figures(60, 100);
}

void test_the_first_quarter_of_the_night_counts(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 10, 0);
    quarters(30, 1440, 25);
    assert_figures(40, 100);
}

void test_a_night_quarter_with_return_is_no_standby(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 250, 1); /* 1000 W used, 1 Wh returned */
    add(DAY, 30, 2, 3);
    quarters(45, 1440, 25);
    assert_figures(100, 1000); /* but it counts for the peak */
}

void test_a_night_of_only_return_has_no_standby(void)
{
    start(DAY);
    for (uint32_t minute = 0; minute <= 1440; minute += QUARTER) {
        add(DAY, minute, 25, 10);
    }
    assert_figures(-1, 100);
}

void test_a_record_off_the_quarter_breaks_the_quarters_beside_it(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 25, 0);
    add(DAY, 31, 1, 0); /* a minute late: neither 00:15-00:30 nor 00:30-00:45 counts */
    add(DAY, 45, 1000, 0);
    quarters(60, 1440, 25);
    assert_figures(100, 100);
}

void test_a_missing_record_breaks_its_quarters(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 25, 0);
    add(DAY, 45, 2, 0); /* half an hour of 2 Wh is no quarter of 8 W */
    quarters(60, 1440, 25);
    assert_figures(100, 100);
}

void test_a_new_series_at_its_end_drops_a_quarter(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 25, 0);
    hist_record_t r = record(DAY, 30, 1, 0);
    r.new_series = true;
    hist_day_add(&s_day, &r);
    add(DAY, 45, 25, 0); /* the quarter after the mark counts again */
    assert_figures(100, 100);
}

void test_a_counter_that_fell_is_no_quarter(void)
{
    start(DAY);
    add(DAY, 0, 25, 0);
    add(DAY, 15, 25, 0);
    s_used -= 1000;
    add(DAY, 30, 0, 0);
    add(DAY, 45, 25, 0);
    assert_figures(100, 100);
}

void test_nothing_whole_is_no_figure(void)
{
    start(DAY);
    assert_figures(-1, -1);
    add(DAY, 15, 25, 0);
    assert_figures(-1, -1);
    add(DAY, 31, 25, 0);
    add(DAY, 46, 25, 0);
    assert_figures(-1, -1);
}

void test_power_stops_at_what_a_record_can_hold(void)
{
    start(DAY);
    add(DAY, 0, 0, 0);
    add(DAY, 15, 20000, 0); /* 80 kW */
    assert_figures(65535, 65535);
    add(DAY, 30, UINT32_MAX - s_used, 0); /* the most a counter can do */
    assert_figures(65535, 65535);
}

void test_both_tariffs_add_up(void)
{
    start(DAY);
    hist_record_t a = { .minute = DAY * 1440 + 60,
                        .delivered_wh = { { 100, true }, { 200, true } } };
    hist_record_t b = { .minute = DAY * 1440 + 75,
                        .delivered_wh = { { 110, true }, { 215, true } } };
    hist_day_add(&s_day, &a);
    hist_day_add(&s_day, &b);
    assert_figures(100, 100);
}

void test_one_tariff_is_enough(void)
{
    start(DAY);
    hist_record_t a = { .minute = DAY * 1440 + 60,
                        .delivered_wh = { { 0, false }, { 200, true } } };
    hist_record_t b = { .minute = DAY * 1440 + 75,
                        .delivered_wh = { { 110, true }, { 215, true } } };
    hist_day_add(&s_day, &a);
    hist_day_add(&s_day, &b);
    assert_figures(60, 60);
}

void test_without_a_delivered_counter_there_is_no_figure(void)
{
    start(DAY);
    hist_record_t a = { .minute = DAY * 1440 + 60, .returned_wh = { { 100, true } } };
    hist_record_t b = { .minute = DAY * 1440 + 75, .returned_wh = { { 100, true } } };
    hist_day_add(&s_day, &a);
    hist_day_add(&s_day, &b);
    assert_figures(-1, -1);
}

void test_only_the_quarters_of_its_day(void)
{
    start(DAY);
    add(DAY - 1, 23 * 60 + 30, 25, 0);
    add(DAY - 1, 23 * 60 + 45, 900, 0); /* yesterday's */
    add(DAY, 0, 800, 0);                /* 23:45-00:00 is yesterday's too */
    add(DAY, 15, 25, 0);
    add(DAY, 23 * 60 + 45, 25, 0);
    add(DAY + 1, 0, 300, 0);  /* 23:45-00:00 is today's last */
    add(DAY + 1, 15, 700, 0); /* tomorrow's */
    assert_figures(100, 1200);
}

void test_the_day_of_25_hours(void)
{
    start(OCT_25);
    for (uint32_t minute = 0; minute <= 165; minute += QUARTER) { /* 00:00-02:45 summer */
        hist_record_t r = record(OCT_25, minute, 25, 0);
        r.summer = true;
        hist_day_add(&s_day, &r);
    }
    add(OCT_25, 120, 5, 0);   /* 02:00 winter time: the quarter from 02:45 summer time, 20 W */
    add(OCT_25, 135, 400, 0); /* the second 02:00-02:15 */
    add(OCT_25, 150, 25, 0);
    assert_figures(20, 1600);
}

void test_a_quarter_on_the_clock_that_is_more_in_time(void)
{
    start(OCT_25);
    hist_record_t a = record(OCT_25, 165, 0, 0); /* 02:45 summer time */
    a.summer = true;
    hist_day_add(&s_day, &a);
    add(OCT_25, 180, 1, 0); /* 03:00 winter time: an hour and a quarter later */
    assert_figures(-1, -1);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_day_of_even_quarters);
    RUN_TEST(test_the_peak_is_the_highest_quarter);
    RUN_TEST(test_standby_is_the_lowest_quarter_of_the_night);
    RUN_TEST(test_the_first_quarter_of_the_night_counts);
    RUN_TEST(test_a_night_quarter_with_return_is_no_standby);
    RUN_TEST(test_a_night_of_only_return_has_no_standby);
    RUN_TEST(test_a_record_off_the_quarter_breaks_the_quarters_beside_it);
    RUN_TEST(test_a_missing_record_breaks_its_quarters);
    RUN_TEST(test_a_new_series_at_its_end_drops_a_quarter);
    RUN_TEST(test_a_counter_that_fell_is_no_quarter);
    RUN_TEST(test_nothing_whole_is_no_figure);
    RUN_TEST(test_power_stops_at_what_a_record_can_hold);
    RUN_TEST(test_both_tariffs_add_up);
    RUN_TEST(test_one_tariff_is_enough);
    RUN_TEST(test_without_a_delivered_counter_there_is_no_figure);
    RUN_TEST(test_only_the_quarters_of_its_day);
    RUN_TEST(test_the_day_of_25_hours);
    RUN_TEST(test_a_quarter_on_the_clock_that_is_more_in_time);
    return UNITY_END();
}
