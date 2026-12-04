#include <string.h>

#include <unity.h>

#include "crc16.h"
#include "hist_keeper.h"
#include "hist_time.h"

/* The keeper's sectors on a pretend flash, with one behind them that nothing may
 * touch. */
#define FLASH_SECTORS (HIST_SECTORS + 1)
#define FLASH_SIZE    (FLASH_SECTORS * HIST_SECTOR_SIZE)
#define Q             (1u << HIST_QUARTERS)
#define H             (1u << HIST_HOURS)
#define D             (1u << HIST_DAYS)

#define DAY           9834u /* 2026-12-04, a Friday */
#define OCT_25        9794u /* 2026-10-25: the clock goes back at 03:00 summer time */
#define AT(day, h, m) ((day) * 1440u + (h) * 60u + (m))

static struct {
    uint8_t bytes[FLASH_SIZE];
    unsigned erases[FLASH_SECTORS];
    unsigned writes;
    int broken_from, broken_to; /* sectors that take no writes */
} s_flash;

static hist_keeper_t s_k;
static uint32_t s_uptime;

static bool flash_read(void *ctx, uint32_t offset, void *out, size_t len)
{
    (void)ctx;
    TEST_ASSERT_TRUE(offset + len <= HIST_SECTORS * HIST_SECTOR_SIZE);
    memcpy(out, &s_flash.bytes[offset], len);
    return true;
}

static bool flash_write(void *ctx, uint32_t offset, const void *data, size_t len)
{
    (void)ctx;
    const uint8_t *bytes = data;
    int sector = (int)(offset / HIST_SECTOR_SIZE);
    TEST_ASSERT_TRUE(offset + len <= HIST_SECTORS * HIST_SECTOR_SIZE);
    if (sector >= s_flash.broken_from && sector <= s_flash.broken_to) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(bytes[i], s_flash.bytes[offset + i] & bytes[i],
                                       "a write to flash that wasn't erased");
        s_flash.bytes[offset + i] = bytes[i];
    }
    s_flash.writes++;
    return true;
}

static bool flash_erase(void *ctx, uint32_t offset)
{
    (void)ctx;
    TEST_ASSERT_TRUE(offset % HIST_SECTOR_SIZE == 0 && offset < HIST_SECTORS * HIST_SECTOR_SIZE);
    memset(&s_flash.bytes[offset], 0xFF, HIST_SECTOR_SIZE);
    s_flash.erases[offset / HIST_SECTOR_SIZE]++;
    return true;
}

static const hist_flash_t FLASH = { flash_read, flash_write, flash_erase, NULL };

void setUp(void)
{
    memset(&s_flash, 0, sizeof(s_flash));
    memset(s_flash.bytes, 0xFF, FLASH_SIZE);
    s_flash.broken_from = s_flash.broken_to = -1;
    s_uptime = 1000;
    TEST_ASSERT_TRUE(hist_keeper_open(&s_k, &FLASH, s_uptime));
}
void tearDown(void)
{
    TEST_ASSERT_EQUAL_MESSAGE(0, s_flash.erases[HIST_SECTORS], "erased past its sectors");
    for (size_t i = HIST_SECTORS * HIST_SECTOR_SIZE; i < FLASH_SIZE; i++) {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0xFF, s_flash.bytes[i], "wrote past its sectors");
    }
}

/* A reading at `minute` with `delivered` Wh on the first counter. */
static hist_record_t reading(uint32_t minute, uint32_t delivered)
{
    return (hist_record_t){ .minute = minute,
                            .gas_age = 1,
                            .delivered_wh = { { delivered, true }, { 2000000, true } },
                            .returned_wh = { { 300000, true }, { 400000, true } },
                            .gas_l = { 5000000, true },
                            .meter = 0x11 };
}

static hist_kept_t keep(const hist_record_t *r)
{
    return hist_keeper_keep(&s_k, r, s_uptime);
}

/* A reading that counts: two telegrams in a row that say it. What became of it. */
static hist_kept_t take(const hist_record_t *r)
{
    hist_kept_t first = keep(r), second = keep(r);
    TEST_ASSERT_TRUE(second.counts);
    return (hist_kept_t){ .counts = true,
                          .new_series = first.new_series || second.new_series,
                          .no_room = first.no_room || second.no_room,
                          .failed = first.failed || second.failed,
                          .written = first.written | second.written };
}

/* The same on a device that has been up as long as the meter's clock says. */
static hist_kept_t at(uint32_t minute, uint32_t delivered)
{
    const hist_record_t r = reading(minute, delivered);
    s_uptime = minute * 60;
    return take(&r);
}

static hist_record_t newest(int ring)
{
    hist_record_t r;
    TEST_ASSERT_TRUE(hist_ring_newest(&s_k.ring[ring], &r));
    return r;
}

static size_t records(int ring, hist_record_t *out, size_t cap)
{
    hist_cursor_t cursor = hist_ring_cursor(&s_k.ring[ring], UINT32_MAX);
    size_t n = 0, got;
    while ((got = hist_ring_read(&s_k.ring[ring], &cursor, &out[n], 1)) > 0) {
        n += got;
        TEST_ASSERT_TRUE(n < cap);
    }
    return n;
}

static size_t count(int ring)
{
    static hist_record_t all[400];
    return records(ring, all, 400);
}

static void assert_plain(hist_kept_t kept, unsigned written)
{
    TEST_ASSERT_FALSE(kept.new_series);
    TEST_ASSERT_FALSE(kept.no_room);
    TEST_ASSERT_FALSE(kept.failed);
    TEST_ASSERT_EQUAL_HEX8(written, kept.written);
}

static void assert_new_series(hist_kept_t kept)
{
    TEST_ASSERT_TRUE(kept.new_series);
    TEST_ASSERT_FALSE(kept.no_room);
    TEST_ASSERT_FALSE(kept.failed);
    TEST_ASSERT_EQUAL_HEX8(Q | H | D, kept.written);
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        TEST_ASSERT_TRUE(newest(ring).new_series);
    }
}

/* ---- a telegram counts when it fits the one before it */

void test_the_first_telegram_only_serves_to_check_the_second(void)
{
    const hist_record_t r = reading(AT(DAY, 14, 7), 1000);
    hist_kept_t kept = keep(&r);
    TEST_ASSERT_FALSE(kept.counts);
    TEST_ASSERT_EQUAL(0, kept.written);
    TEST_ASSERT_EQUAL(0, s_flash.writes);

    kept = keep(&r);
    TEST_ASSERT_TRUE(kept.counts);
    assert_new_series(kept);
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        TEST_ASSERT_EQUAL(1, count(ring));
        TEST_ASSERT_EQUAL_UINT32(AT(DAY, 14, 7), newest(ring).minute);
        TEST_ASSERT_EQUAL_UINT32(1000, newest(ring).delivered_wh[0].value);
        TEST_ASSERT_EQUAL_UINT32(5000000, newest(ring).gas_l.value);
    }
}

static bool fits(hist_record_t before, hist_record_t now)
{
    setUp();
    keep(&before);
    return keep(&now).counts;
}

void test_what_fits(void)
{
    const uint32_t t = AT(DAY, 14, 7);
    hist_record_t a = reading(t, 1000), b = reading(t, 1000);
    TEST_ASSERT_TRUE(fits(a, b));
    TEST_ASSERT_TRUE(fits(a, reading(t + 5, 1000)));
    TEST_ASSERT_FALSE(fits(a, reading(t + 6, 1000)));
    TEST_ASSERT_FALSE(fits(a, reading(t - 1, 1000)));
    TEST_ASSERT_FALSE(fits(a, reading(t + 525600, 1000))); /* a year on */

    TEST_ASSERT_FALSE(fits(a, reading(t, 999)));
    TEST_ASSERT_TRUE(fits(a, reading(t, 2000))); /* the slack */
    TEST_ASSERT_FALSE(fits(a, reading(t, 2001)));
    TEST_ASSERT_TRUE(fits(a, reading(t + 2, 4000))); /* 60 kW for two minutes on top */
    TEST_ASSERT_FALSE(fits(a, reading(t + 2, 4001)));
    TEST_ASSERT_FALSE(fits(a, reading(t, 9001000))); /* a wrong digit */

    b = a;
    b.returned_wh[1].value -= 1;
    TEST_ASSERT_FALSE(fits(a, b));
    b = a;
    b.returned_wh[1].value += 2001;
    TEST_ASSERT_FALSE(fits(a, b));
    b = a;
    b.meter = 0x12;
    TEST_ASSERT_FALSE(fits(a, b));

    b = a;
    b.gas_l.value -= 1;
    TEST_ASSERT_FALSE(fits(a, b));
    b = a;
    b.gas_l.value += 50000; /* an hour's worth at once, on DSMR 4 */
    TEST_ASSERT_TRUE(fits(a, b));
    b.gas_l.value += 1;
    TEST_ASSERT_FALSE(fits(a, b));

    b = a; /* a counter that only one of them has says nothing */
    b.delivered_wh[0].present = false;
    b.gas_l.present = false;
    TEST_ASSERT_TRUE(fits(a, b));
    TEST_ASSERT_TRUE(fits(b, a));
}

void test_summer_time_ending_fits(void)
{
    hist_record_t a = reading(AT(OCT_25, 2, 59), 1000), b = reading(AT(OCT_25, 2, 0), 1000);
    a.summer = true;
    TEST_ASSERT_TRUE(fits(a, b));
    TEST_ASSERT_FALSE(fits(b, a));
}

void test_one_wrong_telegram_changes_nothing(void)
{
    const uint32_t t = AT(DAY, 15, 1);
    at(AT(DAY, 15, 0), 5000);
    unsigned writes = s_flash.writes;

    hist_record_t wrong[5] = { reading(t, 9005000), reading(t, 4000), reading(t + 600000, 5000),
                               reading(t - 1000, 5000), reading(t, 5000) };
    wrong[4].meter = 0x99;
    for (int i = 0; i < 5; i++) {
        const hist_record_t good = reading(t, 5000 + (uint32_t)i);
        TEST_ASSERT_TRUE(keep(&good).counts);
        hist_kept_t kept = keep(&wrong[i]);
        TEST_ASSERT_FALSE(kept.counts);
        TEST_ASSERT_FALSE(kept.new_series);
        kept = keep(&good); /* it doesn't fit the wrong one */
        TEST_ASSERT_FALSE(kept.counts);
        kept = keep(&good);
        TEST_ASSERT_TRUE(kept.counts);
        TEST_ASSERT_FALSE(kept.new_series);
    }
    TEST_ASSERT_EQUAL(writes, s_flash.writes);
}

void test_a_wrong_telegram_at_the_quarter_only_delays_its_record(void)
{
    at(AT(DAY, 15, 0), 5000);
    const hist_record_t wrong = reading(AT(DAY, 15, 15), 9005000),
                        good = reading(AT(DAY, 15, 15), 5100);
    s_uptime += 900;
    TEST_ASSERT_EQUAL(0, keep(&wrong).written);
    TEST_ASSERT_EQUAL(0, keep(&good).written);
    assert_plain(keep(&good), Q);
    TEST_ASSERT_EQUAL_UINT32(5100, newest(HIST_QUARTERS).delivered_wh[0].value);
}

/* ---- the rules */

void test_nothing_more_in_the_same_quarter(void)
{
    assert_new_series(at(AT(DAY, 14, 7), 1000));
    assert_plain(at(AT(DAY, 14, 8), 1010), 0);
    assert_plain(at(AT(DAY, 14, 14), 1020), 0);
    TEST_ASSERT_EQUAL(1, count(HIST_QUARTERS));
}

void test_a_record_each_quarter_hour_and_day(void)
{
    at(AT(DAY, 14, 7), 1000);
    assert_plain(at(AT(DAY, 14, 15), 1100), Q);
    assert_plain(at(AT(DAY, 14, 30), 1200), Q);
    assert_plain(at(AT(DAY, 14, 44), 1250), 0);
    assert_plain(at(AT(DAY, 15, 0), 1300), Q | H);
    assert_plain(at(AT(DAY, 23, 45), 1400), Q | H);
    assert_plain(at(AT(DAY + 1, 0, 0), 1500), Q | H | D);
    assert_plain(at(AT(DAY + 1, 0, 1), 1500), 0);

    TEST_ASSERT_EQUAL(6, count(HIST_QUARTERS));
    TEST_ASSERT_EQUAL(4, count(HIST_HOURS));
    TEST_ASSERT_EQUAL(2, count(HIST_DAYS));
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        TEST_ASSERT_FALSE(newest(ring).new_series);
        TEST_ASSERT_EQUAL_UINT32(AT(DAY + 1, 0, 0), newest(ring).minute);
        TEST_ASSERT_EQUAL_UINT32(1500, newest(ring).delivered_wh[0].value);
    }
}

void test_time_away_is_closed_with_one_record_per_ring(void)
{
    at(AT(DAY, 14, 7), 1000);
    assert_plain(at(AT(DAY + 3, 9, 20), 40000), Q | H | D);
    TEST_ASSERT_EQUAL(2, count(HIST_QUARTERS));
    TEST_ASSERT_EQUAL(2, count(HIST_DAYS));
}

void test_the_two_0200s_of_october_are_two_hours(void)
{
    static const struct {
        uint32_t minute;
        bool summer;
        unsigned written;
    } RUN[] = {
        { AT(OCT_25, 1, 45), true, Q | H | D }, /* the first: a new series */
        { AT(OCT_25, 2, 0), true, Q | H },      { AT(OCT_25, 2, 15), true, Q },
        { AT(OCT_25, 2, 45), true, Q },         { AT(OCT_25, 2, 0), false, Q | H },
        { AT(OCT_25, 2, 15), false, Q },        { AT(OCT_25, 3, 0), false, Q | H },
    };
    for (size_t i = 0; i < sizeof(RUN) / sizeof(RUN[0]); i++) {
        hist_record_t r = reading(RUN[i].minute, 1000 + 10 * (uint32_t)i);
        r.summer = RUN[i].summer;
        s_uptime += 900;
        hist_kept_t kept = take(&r);
        TEST_ASSERT_EQUAL(i == 0, kept.new_series);
        TEST_ASSERT_EQUAL_HEX8(RUN[i].written, kept.written);
    }
    static hist_record_t hours[10];
    TEST_ASSERT_EQUAL(4, records(HIST_HOURS, hours, 10));
    TEST_ASSERT_EQUAL_UINT32(AT(OCT_25, 2, 0), hours[1].minute);
    TEST_ASSERT_TRUE(hours[1].summer);
    TEST_ASSERT_EQUAL_UINT32(AT(OCT_25, 2, 0), hours[2].minute);
    TEST_ASSERT_FALSE(hours[2].summer);
}

void test_another_meter_is_a_new_series(void)
{
    at(AT(DAY, 14, 7), 1000);
    hist_record_t r = reading(AT(DAY, 14, 8), 1000);
    r.meter = 0x12;
    assert_new_series(take(&r));
    TEST_ASSERT_EQUAL(2, count(HIST_DAYS));
    TEST_ASSERT_EQUAL_UINT8(0x12, newest(HIST_QUARTERS).meter);
}

void test_a_counter_that_fell_is_a_new_series(void)
{
    at(AT(DAY, 14, 7), 1000);
    assert_new_series(at(AT(DAY, 14, 8), 999));

    hist_record_t r = reading(AT(DAY, 14, 9), 999);
    r.returned_wh[1].value -= 1;
    s_uptime += 43200; /* room for a third */
    assert_new_series(take(&r));
}

void test_a_clock_a_little_behind_waits(void)
{
    assert_new_series(at(AT(DAY, 15, 0), 5000));
    unsigned writes = s_flash.writes;
    s_uptime += 60;
    hist_record_t r = reading(AT(DAY, 14, 31), 5000);
    assert_plain(take(&r), 0);
    r = reading(AT(DAY, 14, 45), 8000); /* 3 kWh meanwhile: it is not the rise that is looked at */
    s_uptime += 900;
    assert_plain(take(&r), 0);
    r = reading(AT(DAY, 13, 0), 8000); /* two hours: still a little */
    assert_plain(take(&r), 0);
    r = reading(AT(DAY, 14, 59), 8000);
    assert_plain(take(&r), 0);
    TEST_ASSERT_EQUAL(writes, s_flash.writes);

    r = reading(AT(DAY, 15, 0), 8010); /* caught up, in the quarter it was in */
    assert_plain(take(&r), 0);
    r = reading(AT(DAY, 15, 15), 8100);
    s_uptime += 900;
    assert_plain(take(&r), Q);
}

void test_the_record_after_waiting_is_a_minute_late(void)
{
    at(AT(DAY, 15, 0), 5000);
    hist_record_t r = reading(AT(DAY, 14, 40), 5000);
    assert_plain(take(&r), 0);
    s_uptime += 2100;
    r = reading(AT(DAY, 15, 15), 5800); /* 35 minutes of energy: no quarter */
    assert_plain(take(&r), Q);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY, 15, 16), newest(HIST_QUARTERS).minute);

    assert_plain(take(&r), 0); /* the next telegrams of 15:15 */
    s_uptime += 900;
    r = reading(AT(DAY, 15, 30), 5900);
    assert_plain(take(&r), Q);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY, 15, 30), newest(HIST_QUARTERS).minute); /* and on time again */
    s_uptime += 1800;
    r = reading(AT(DAY, 16, 0), 6000);
    assert_plain(take(&r), Q | H);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY, 16, 0), newest(HIST_HOURS).minute);
}

void test_a_clock_far_behind_is_a_new_series(void)
{
    at(AT(DAY, 15, 0), 5000);
    assert_new_series(at(AT(DAY, 12, 59), 5000));
    assert_plain(at(AT(DAY, 13, 0), 5001), Q | H); /* and it goes on from there */
}

void test_more_than_a_house_can_use_is_a_new_series(void)
{
    at(AT(DAY, 15, 0), 5000);
    assert_plain(at(AT(DAY, 15, 15), 5000 + 16000), Q); /* 60 kW for the quarter, and the slack */
    assert_new_series(at(AT(DAY, 15, 30), 21000 + 16001));

    hist_record_t r = reading(AT(DAY, 15, 45), 37001);
    r.returned_wh[0].value += 16001;
    s_uptime += 43200; /* room for a third */
    assert_new_series(take(&r));
}

void test_after_a_month_away_a_month_of_use_is_fine(void)
{
    at(AT(DAY, 15, 0), 5000);
    assert_plain(at(AT(DAY + 30, 15, 0), 5000 + 43201000), Q | H | D);
    setUp();
    at(AT(DAY, 15, 0), 5000);
    assert_new_series(at(AT(DAY + 30, 15, 0), 5000 + 43201001));
}

void test_gas_never_starts_a_new_series(void)
{
    at(AT(DAY, 15, 0), 5000);
    hist_record_t r = reading(AT(DAY, 15, 15), 5100);
    r.gas_l.value -= 4000000; /* another gas meter */
    s_uptime += 900;
    assert_plain(take(&r), Q);
    r = reading(AT(DAY, 15, 30), 5200);
    r.gas_l.value += 500000000;
    s_uptime += 900;
    assert_plain(take(&r), Q);
    TEST_ASSERT_EQUAL_UINT32(505000000, newest(HIST_QUARTERS).gas_l.value);
}

void test_a_counter_that_comes_or_goes_is_no_new_series(void)
{
    at(AT(DAY, 15, 0), 5000);
    hist_record_t r = reading(AT(DAY, 15, 15), 5100);
    r.delivered_wh[1].present = false;
    r.returned_wh[0].present = false;
    s_uptime += 900;
    assert_plain(take(&r), Q);
    TEST_ASSERT_FALSE(newest(HIST_QUARTERS).delivered_wh[1].present);
    r = reading(AT(DAY, 15, 30), 5200);
    r.delivered_wh[1].value = 7; /* lower than before it went, but not than the newest */
    s_uptime += 900;
    assert_plain(take(&r), Q);
}

/* ---- the budgets */

void test_a_third_new_series_waits_for_room(void)
{
    at(AT(DAY, 14, 7), 1000);
    hist_record_t r = reading(AT(DAY, 14, 8), 1000);
    r.meter = 0x12;
    assert_new_series(take(&r));
    unsigned writes = s_flash.writes;

    r.meter = 0x13;
    hist_kept_t kept = take(&r);
    TEST_ASSERT_TRUE(kept.no_room);
    TEST_ASSERT_FALSE(kept.new_series);
    TEST_ASSERT_EQUAL(0, kept.written);
    s_uptime += 43199;
    TEST_ASSERT_TRUE(take(&r).no_room);
    TEST_ASSERT_EQUAL(writes, s_flash.writes);
    TEST_ASSERT_EQUAL_UINT8(0x12, newest(HIST_DAYS).meter);

    s_uptime += 1;
    assert_new_series(take(&r));
    TEST_ASSERT_EQUAL_UINT8(0x13, newest(HIST_DAYS).meter);
}

void test_new_series_and_records_dont_take_each_others_room(void)
{
    at(AT(DAY, 14, 7), 1000);
    hist_record_t r = reading(AT(DAY, 14, 8), 1000);
    r.meter = 0x12;
    assert_new_series(take(&r)); /* both new series are used up */
    for (uint32_t i = 1; i <= 2; i++) {
        r.minute = AT(DAY, 14, 8) + 15 * i;
        assert_plain(take(&r), Q);
    }
}

void test_a_clock_that_runs_away_finds_no_room(void)
{
    at(AT(DAY, 14, 7), 1000);
    s_uptime += 5;
    hist_record_t r = reading(AT(DAY, 14, 22), 1000);
    assert_plain(take(&r), Q);
    r.minute = AT(DAY, 14, 37);
    assert_plain(take(&r), Q);
    r.minute = AT(DAY, 14, 52);
    hist_kept_t kept = take(&r);
    TEST_ASSERT_TRUE(kept.no_room);
    TEST_ASSERT_EQUAL(0, kept.written);
    r.minute = AT(DAY, 15, 7); /* the hours ring has room of its own */
    kept = take(&r);
    TEST_ASSERT_TRUE(kept.no_room);
    TEST_ASSERT_EQUAL_HEX8(H, kept.written);

    s_uptime += 449;
    TEST_ASSERT_EQUAL(0, take(&r).written);
    s_uptime += 1; /* the record that waited */
    assert_plain(take(&r), Q);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY, 15, 7), newest(HIST_QUARTERS).minute);
}

/* ---- trouble */

void test_a_ring_that_missed_its_mark_gets_it_with_its_next_record(void)
{
    s_flash.broken_from = 6; /* the days ring */
    s_flash.broken_to = 7;
    hist_kept_t kept = at(AT(DAY, 14, 7), 1000);
    TEST_ASSERT_TRUE(kept.new_series);
    TEST_ASSERT_TRUE(kept.failed);
    TEST_ASSERT_EQUAL_HEX8(Q | H, kept.written);

    s_flash.broken_from = s_flash.broken_to = -1;
    kept = at(AT(DAY, 14, 8), 1010);
    TEST_ASSERT_FALSE(kept.new_series);
    TEST_ASSERT_EQUAL_HEX8(D, kept.written);
    TEST_ASSERT_TRUE(newest(HIST_DAYS).new_series);
    TEST_ASSERT_EQUAL_UINT32(1010, newest(HIST_DAYS).delivered_wh[0].value);
    assert_plain(at(AT(DAY, 14, 9), 1020), 0);
}

void test_a_flash_that_takes_nothing_is_not_hammered(void)
{
    s_flash.broken_from = 0;
    s_flash.broken_to = 7;
    hist_record_t r = reading(AT(DAY, 14, 7), 1000);
    for (int i = 0; i < 1000; i++) {
        keep(&r);
        s_uptime += 1;
    }
    s_flash.broken_from = s_flash.broken_to = -1;
    for (int sector = 0; sector < HIST_SECTORS; sector++) {
        TEST_ASSERT_LESS_OR_EQUAL(2, s_flash.erases[sector]);
    }
}

void test_it_goes_on_where_it_was_after_a_start(void)
{
    at(AT(DAY, 14, 7), 1000);
    at(AT(DAY, 14, 20), 1100);
    TEST_ASSERT_TRUE(hist_keeper_open(&s_k, &FLASH, 5));
    s_uptime = 5;
    hist_record_t r = reading(AT(DAY, 14, 25), 1150);
    assert_plain(take(&r), 0);
    r = reading(AT(DAY, 14, 31), 1200);
    assert_plain(take(&r), Q);
    r = reading(AT(DAY, 15, 2), 1100); /* lower than what the flash holds */
    assert_new_series(take(&r));
}

/* Gives the first sector of `ring` a header of a layout that isn't known yet. */
static void make_foreign(int ring)
{
    static const uint8_t FIRST[HIST_RINGS] = { 0, 3, 6 };
    uint8_t *header = &s_flash.bytes[FIRST[ring] * HIST_SECTOR_SIZE];
    memset(header, 0, HIST_RECORD_SIZE);
    memcpy(header, "PHIS", 4);
    header[4] = HIST_LAYOUT + 1;
    header[6] = 48;
    header[8] = 1;
    unsigned crc = crc16_arc(header, 30) ^ 0x4853u;
    header[30] = (uint8_t)crc;
    header[31] = (uint8_t)(crc >> 8);
}

void test_a_ring_it_cant_use_takes_no_part(void)
{
    static uint8_t before[3 * HIST_SECTOR_SIZE];
    at(AT(DAY, 14, 7), 1000);
    make_foreign(HIST_HOURS);
    memcpy(before, &s_flash.bytes[3 * HIST_SECTOR_SIZE], sizeof(before));
    TEST_ASSERT_TRUE(hist_keeper_open(&s_k, &FLASH, s_uptime));
    TEST_ASSERT_EQUAL(HIST_RING_FOREIGN, s_k.ring[HIST_HOURS].status);

    assert_plain(at(AT(DAY, 15, 0), 1100), Q);
    assert_plain(at(AT(DAY + 1, 0, 0), 1200), Q | D);
    hist_record_t r = reading(AT(DAY + 1, 0, 1), 1200);
    r.meter = 0x12;
    hist_kept_t kept = take(&r);
    TEST_ASSERT_TRUE(kept.new_series);
    TEST_ASSERT_FALSE(kept.failed);
    TEST_ASSERT_EQUAL_HEX8(Q | D, kept.written);
    TEST_ASSERT_EQUAL_MEMORY(before, &s_flash.bytes[3 * HIST_SECTOR_SIZE], sizeof(before));
}

void test_without_the_quarters_the_hours_are_on_time_again_after_waiting(void)
{
    at(AT(DAY, 14, 7), 1000);
    make_foreign(HIST_QUARTERS);
    TEST_ASSERT_TRUE(hist_keeper_open(&s_k, &FLASH, s_uptime));
    assert_plain(at(AT(DAY, 15, 0), 1100), H);
    hist_record_t r = reading(AT(DAY, 14, 40), 1100);
    assert_plain(take(&r), 0);
    s_uptime += 4800;
    r = reading(AT(DAY, 16, 0), 1900); /* 80 minutes of energy: no hour */
    assert_plain(take(&r), H);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY, 16, 1), newest(HIST_HOURS).minute);

    s_uptime += 3600;
    r = reading(AT(DAY, 17, 0), 2000);
    assert_plain(take(&r), H);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY, 17, 0), newest(HIST_HOURS).minute);
}

void test_without_a_ring_it_can_use_nothing_is_written(void)
{
    static uint8_t before[FLASH_SIZE];
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        make_foreign(ring);
    }
    memcpy(before, s_flash.bytes, FLASH_SIZE);
    TEST_ASSERT_FALSE(hist_keeper_open(&s_k, &FLASH, s_uptime));
    const hist_record_t r = reading(AT(DAY, 14, 7), 1000);
    keep(&r);
    hist_kept_t kept = keep(&r);
    TEST_ASSERT_TRUE(kept.counts); /* the minutes still want to know */
    TEST_ASSERT_FALSE(kept.new_series);
    TEST_ASSERT_FALSE(kept.no_room);
    TEST_ASSERT_EQUAL(0, kept.written);
    TEST_ASSERT_EQUAL_MEMORY(before, s_flash.bytes, FLASH_SIZE);
}

/* ---- the day record's figures */

void test_a_day_record_carries_the_figures_of_the_day_before(void)
{
    uint32_t wh = 1000;
    at(AT(DAY - 1, 23, 50), wh);
    for (uint32_t minute = 0; minute <= 1440; minute += 15) {
        wh += minute == 3 * 60 ? 10 : minute == 17 * 60 + 15 ? 500 : 25;
        hist_kept_t kept = at(AT(DAY, 0, minute), wh);
        TEST_ASSERT_FALSE(kept.no_room);
        if (minute == 0) { /* nothing is known of the day before */
            TEST_ASSERT_FALSE(newest(HIST_DAYS).lowest_w.present);
            TEST_ASSERT_FALSE(newest(HIST_DAYS).peak_w.present);
        }
    }
    const hist_record_t day = newest(HIST_DAYS);
    TEST_ASSERT_EQUAL_UINT32(AT(DAY + 1, 0, 0), day.minute);
    TEST_ASSERT_TRUE(day.lowest_w.present);
    TEST_ASSERT_EQUAL_UINT32(40, day.lowest_w.value);
    TEST_ASSERT_TRUE(day.peak_w.present);
    TEST_ASSERT_EQUAL_UINT32(2000, day.peak_w.value);
    TEST_ASSERT_FALSE(newest(HIST_QUARTERS).peak_w.present);
    TEST_ASSERT_FALSE(newest(HIST_HOURS).lowest_w.present);
}

/* ---- wear: a year of telegrams, one every ten seconds */

#define YEAR_S     (365u * 86400)
#define TELEGRAM_S 10
#define START      AT(DAY, 0, 0)

static unsigned most_erases(void)
{
    unsigned most = 0;
    for (int sector = 0; sector < HIST_SECTORS; sector++) {
        most = s_flash.erases[sector] > most ? s_flash.erases[sector] : most;
    }
    return most;
}

void test_a_year_of_a_normal_meter(void)
{
    for (uint32_t s = 0; s < YEAR_S; s += TELEGRAM_S) {
        const hist_record_t r = reading(START + s / 60, 1000 + s / TELEGRAM_S);
        s_uptime = s;
        hist_kept_t kept = keep(&r);
        TEST_ASSERT_FALSE(kept.no_room);
        TEST_ASSERT_FALSE(kept.failed);
        TEST_ASSERT_EQUAL(s == TELEGRAM_S, kept.new_series);
    }
    TEST_ASSERT_LESS_OR_EQUAL(100, most_erases());
    TEST_ASSERT_UINT_WITHIN(3, 277, s_flash.erases[0] + s_flash.erases[1] + s_flash.erases[2]);
    TEST_ASSERT_UINT_WITHIN(2, 69, s_flash.erases[3] + s_flash.erases[4] + s_flash.erases[5]);
    TEST_ASSERT_UINT_WITHIN(1, 3, s_flash.erases[6] + s_flash.erases[7]);
    TEST_ASSERT_EQUAL_UINT32(START + YEAR_S / 60 - 1440, newest(HIST_DAYS).minute);
    TEST_ASSERT_GREATER_OR_EQUAL(254, count(HIST_QUARTERS));
    TEST_ASSERT_GREATER_OR_EQUAL(254, count(HIST_HOURS));
    TEST_ASSERT_GREATER_OR_EQUAL(127, count(HIST_DAYS));
}

/* The worst a meter can do, a pair of telegrams at a time so that they count.
 * Returns how often the sector that had it worst was erased. */
static unsigned a_year_of(hist_record_t (*telegram)(uint32_t s, uint32_t pair))
{
    setUp();
    for (uint32_t s = 0; s < YEAR_S; s += TELEGRAM_S) {
        const hist_record_t r = telegram(s, s / (2 * TELEGRAM_S));
        s_uptime = s;
        TEST_ASSERT_FALSE(keep(&r).failed);
    }
    TEST_ASSERT_LESS_OR_EQUAL(200, most_erases());
    return most_erases();
}

static hist_record_t clock_back_and_forth(uint32_t s, uint32_t pair)
{
    return reading(START + s / 60 - (pair % 2 ? 180 : 0), 1000);
}

static hist_record_t clock_running_away(uint32_t s, uint32_t pair)
{
    (void)s;
    return reading((uint32_t)(((uint64_t)START + (uint64_t)pair * 1440) % HIST_TIME_END), 1000);
}

static hist_record_t clock_a_quarter_a_pair(uint32_t s, uint32_t pair)
{
    (void)s;
    return reading((uint32_t)(((uint64_t)START + (uint64_t)pair * 15) % HIST_TIME_END), 1000);
}

static hist_record_t two_meters_taking_turns(uint32_t s, uint32_t pair)
{
    hist_record_t r = reading(START + s / 60, 1000);
    r.meter = pair % 2 ? 0x11 : 0x12;
    return r;
}

void test_a_year_of_the_worst_meters(void)
{
    /* The first and the last are held by the budget for new series, and hardly do
     * more than a normal meter; the other two are held by the rings' own. */
    TEST_ASSERT_GREATER_THAN(90, a_year_of(clock_back_and_forth));
    TEST_ASSERT_GREATER_THAN(150, a_year_of(clock_running_away));
    TEST_ASSERT_GREATER_THAN(150, a_year_of(clock_a_quarter_a_pair));
    TEST_ASSERT_GREATER_THAN(90, a_year_of(two_meters_taking_turns));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_first_telegram_only_serves_to_check_the_second);
    RUN_TEST(test_what_fits);
    RUN_TEST(test_summer_time_ending_fits);
    RUN_TEST(test_one_wrong_telegram_changes_nothing);
    RUN_TEST(test_a_wrong_telegram_at_the_quarter_only_delays_its_record);
    RUN_TEST(test_nothing_more_in_the_same_quarter);
    RUN_TEST(test_a_record_each_quarter_hour_and_day);
    RUN_TEST(test_time_away_is_closed_with_one_record_per_ring);
    RUN_TEST(test_the_two_0200s_of_october_are_two_hours);
    RUN_TEST(test_another_meter_is_a_new_series);
    RUN_TEST(test_a_counter_that_fell_is_a_new_series);
    RUN_TEST(test_a_clock_a_little_behind_waits);
    RUN_TEST(test_the_record_after_waiting_is_a_minute_late);
    RUN_TEST(test_without_the_quarters_the_hours_are_on_time_again_after_waiting);
    RUN_TEST(test_a_clock_far_behind_is_a_new_series);
    RUN_TEST(test_more_than_a_house_can_use_is_a_new_series);
    RUN_TEST(test_after_a_month_away_a_month_of_use_is_fine);
    RUN_TEST(test_gas_never_starts_a_new_series);
    RUN_TEST(test_a_counter_that_comes_or_goes_is_no_new_series);
    RUN_TEST(test_a_third_new_series_waits_for_room);
    RUN_TEST(test_new_series_and_records_dont_take_each_others_room);
    RUN_TEST(test_a_clock_that_runs_away_finds_no_room);
    RUN_TEST(test_a_ring_that_missed_its_mark_gets_it_with_its_next_record);
    RUN_TEST(test_a_flash_that_takes_nothing_is_not_hammered);
    RUN_TEST(test_it_goes_on_where_it_was_after_a_start);
    RUN_TEST(test_a_ring_it_cant_use_takes_no_part);
    RUN_TEST(test_without_a_ring_it_can_use_nothing_is_written);
    RUN_TEST(test_a_day_record_carries_the_figures_of_the_day_before);
    RUN_TEST(test_a_year_of_a_normal_meter);
    RUN_TEST(test_a_year_of_the_worst_meters);
    return UNITY_END();
}
