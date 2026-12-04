#include <string.h>

#include <unity.h>

#include "crc16.h"
#include "hist_ring.h"

/* A ring of SECTORS sectors on a pretend flash, with a sector on either side that
 * nothing may touch. */
#define SECTORS       3
#define GUARD         1
#define FLASH_SECTORS (SECTORS + 2 * GUARD)
#define FLASH_SIZE    (FLASH_SECTORS * HIST_SECTOR_SIZE)
#define BASE          (GUARD * HIST_SECTOR_SIZE)
#define RING_ID       1
#define PER_SECTOR    HIST_RECORDS_PER_SECTOR
#define HOLDS         (SECTORS * PER_SECTOR)       /* at most */
#define KEEPS         ((SECTORS - 1) * PER_SECTOR) /* at least, once it has gone round */
#define NO_CUT        (-1L)

typedef enum {
    ERASE_CUT_UNTOUCHED, /* nothing happened yet */
    ERASE_CUT_HALF,      /* the first half is erased */
    ERASE_CUT_PARTLY,    /* some bits of every byte went to one */
    ERASE_CUT_JUNK,      /* the sector is noise */
    ERASE_CUT_FORGED,    /* the worst there is: its slots hold whole records nobody wrote */
    ERASE_CUT_KINDS,
} erase_cut_t;

typedef struct {
    uint8_t bytes[FLASH_SIZE];
    unsigned erases[FLASH_SECTORS];
    unsigned reads;
    bool on;               /* off after a power cut, until power_on() */
    long write_bytes_left; /* the power goes when this many more bytes were written */
    long erases_left;      /* the power goes in the erase after this many */
    erase_cut_t erase_cut;
    long spoil_in;    /* this many writes from now, */
    unsigned spoil_n; /* this many writes in a row store a wrong bit */
    uint32_t noise;
} flash_t;

static flash_t s_flash;
static hist_ring_t s_ring;

static uint8_t noise(flash_t *f)
{
    f->noise ^= f->noise << 13;
    f->noise ^= f->noise >> 17;
    f->noise ^= f->noise << 5;
    return (uint8_t)(f->noise >> 8);
}

static void assert_in_ring(uint32_t offset, size_t len)
{
    TEST_ASSERT_TRUE_MESSAGE(offset >= BASE && offset + len <= BASE + SECTORS * HIST_SECTOR_SIZE,
                             "the ring reached outside its sectors");
}

static bool flash_read(void *ctx, uint32_t offset, void *out, size_t len)
{
    flash_t *f = ctx;
    assert_in_ring(offset, len);
    TEST_ASSERT_TRUE_MESSAGE(f->on, "read without power");
    f->reads++;
    memcpy(out, &f->bytes[offset], len);
    return true;
}

static bool flash_write(void *ctx, uint32_t offset, const void *data, size_t len)
{
    flash_t *f = ctx;
    const uint8_t *bytes = data;
    assert_in_ring(offset, len);
    if (!f->on) {
        return false;
    }
    bool spoil = f->spoil_n > 0 && f->spoil_in == 0;
    if (f->spoil_n > 0 && f->spoil_in > 0) {
        f->spoil_in--;
    }
    for (size_t i = 0; i < len; i++) {
        if (f->write_bytes_left == 0) {
            f->on = false;
            return false;
        }
        if (f->write_bytes_left > 0) {
            f->write_bytes_left--;
        }
        /* Flash can only clear bits: what is written has to fit what is there. */
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(bytes[i], f->bytes[offset + i] & bytes[i],
                                       "a write to flash that wasn't erased");
        uint8_t value = bytes[i];
        if (spoil && value != 0) {
            value &= (uint8_t)(value - 1); /* one bit too many cleared */
            spoil = false;
            f->spoil_n--;
        }
        f->bytes[offset + i] &= value;
    }
    return true;
}

static bool flash_erase(void *ctx, uint32_t offset)
{
    flash_t *f = ctx;
    assert_in_ring(offset, HIST_SECTOR_SIZE);
    TEST_ASSERT_EQUAL_MESSAGE(0, offset % HIST_SECTOR_SIZE, "an erase that isn't of a sector");
    if (!f->on) {
        return false;
    }
    uint8_t *sector = &f->bytes[offset];
    if (f->erases_left == 0) {
        for (size_t i = 0; i < HIST_SECTOR_SIZE; i++) {
            if (f->erase_cut == ERASE_CUT_HALF && i < HIST_SECTOR_SIZE / 2) {
                sector[i] = 0xFF;
            } else if (f->erase_cut == ERASE_CUT_PARTLY) {
                sector[i] |= noise(f);
            } else if (f->erase_cut == ERASE_CUT_JUNK) {
                sector[i] = noise(f);
            }
        }
        for (uint32_t slot = 1; f->erase_cut == ERASE_CUT_FORGED && slot <= PER_SECTOR; slot++) {
            const hist_record_t forged = { .minute = 1000000 + slot,
                                           .delivered_wh = { { 1000000 + slot, true } } };
            hist_record_pack(&forged, &sector[slot * HIST_RECORD_SIZE]);
        }
        f->on = false;
        return false;
    }
    if (f->erases_left > 0) {
        f->erases_left--;
    }
    memset(sector, 0xFF, HIST_SECTOR_SIZE);
    f->erases[offset / HIST_SECTOR_SIZE]++;
    return true;
}

static const hist_flash_t FLASH = { flash_read, flash_write, flash_erase, &s_flash };

/* A flash fresh from the factory (all ones) or one that held something else. */
static void new_flash(bool junk)
{
    memset(&s_flash, 0, sizeof(s_flash));
    s_flash.on = true;
    s_flash.write_bytes_left = s_flash.erases_left = NO_CUT;
    s_flash.noise = 0x1234567;
    for (size_t i = 0; i < FLASH_SIZE; i++) {
        s_flash.bytes[i] = junk ? noise(&s_flash) : 0xFF;
    }
}

static void power_on(void)
{
    s_flash.on = true;
    s_flash.write_bytes_left = s_flash.erases_left = NO_CUT;
}

static hist_ring_status_t open_ring(void)
{
    return hist_ring_open(&s_ring, &FLASH, BASE, SECTORS, RING_ID);
}

void setUp(void)
{
    new_flash(false);
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
}
void tearDown(void) {}

/* Record number `i`: told apart by its first counter. */
static hist_record_t record(uint32_t i)
{
    return (hist_record_t){ .minute = i, .delivered_wh = { { i, true } }, .meter = (uint8_t)i };
}

static bool append(uint32_t i)
{
    const hist_record_t r = record(i);
    return hist_ring_append(&s_ring, &r);
}

static void append_all(uint32_t from, uint32_t count)
{
    for (uint32_t i = from; i < from + count; i++) {
        TEST_ASSERT_TRUE(append(i));
    }
}

/* The numbers of the records from `cursor` on, read a few at a time. */
static size_t read_from(hist_cursor_t cursor, uint32_t *numbers, size_t cap)
{
    size_t n = 0;
    for (;;) {
        hist_record_t batch[7];
        size_t got = hist_ring_read(&s_ring, &cursor, batch, 7);
        if (got == 0) {
            return n;
        }
        for (size_t i = 0; i < got; i++) {
            TEST_ASSERT_TRUE_MESSAGE(n < cap, "more records than the ring can hold");
            TEST_ASSERT_EQUAL_UINT32(batch[i].delivered_wh[0].value, batch[i].minute);
            numbers[n++] = batch[i].minute;
        }
    }
}

static size_t read_all(uint32_t *numbers)
{
    return read_from(hist_ring_cursor(&s_ring, UINT32_MAX), numbers, HOLDS);
}

/* The ring holds the records up to number `next` - 1 in order, and at least
 * `at_least` of them. */
static void assert_holds_up_to(uint32_t next, size_t at_least)
{
    uint32_t numbers[HOLDS];
    size_t n = read_all(numbers);
    TEST_ASSERT_GREATER_OR_EQUAL(at_least, n);
    for (size_t i = 0; i < n; i++) {
        TEST_ASSERT_EQUAL_UINT32(next - n + i, numbers[i]);
    }
}

static size_t min(size_t a, size_t b)
{
    return a < b ? a : b;
}

void test_an_empty_ring(void)
{
    uint32_t numbers[HOLDS];
    hist_record_t r;
    TEST_ASSERT_EQUAL(0, read_all(numbers));
    TEST_ASSERT_FALSE(hist_ring_newest(&s_ring, &r));
    TEST_ASSERT_EQUAL(0, s_flash.erases[GUARD]); /* opening erases nothing */
}

void test_records_come_back_in_order(void)
{
    static const uint32_t COUNTS[] = { 1, 126, 127, 128, 254, 255, 380, 381, 382, 1000 };
    for (size_t c = 0; c < sizeof(COUNTS) / sizeof(COUNTS[0]); c++) {
        setUp();
        append_all(0, COUNTS[c]);
        assert_holds_up_to(COUNTS[c], min(COUNTS[c], KEEPS));
        hist_record_t newest;
        TEST_ASSERT_TRUE(hist_ring_newest(&s_ring, &newest));
        TEST_ASSERT_EQUAL_UINT32(COUNTS[c] - 1, newest.minute);
    }
}

void test_it_keeps_what_it_says(void)
{
    uint32_t numbers[HOLDS];
    append_all(0, HOLDS);
    TEST_ASSERT_EQUAL(HOLDS, read_all(numbers)); /* full: every sector */
    append_all(HOLDS, 1);
    TEST_ASSERT_EQUAL(KEEPS + 1, read_all(numbers)); /* the oldest sector made room */
}

/* Each read of the flash keeps every task waiting for a moment. */
void test_a_whole_ring_takes_few_reads(void)
{
    append_all(0, HOLDS);
    s_flash.reads = 0;
    hist_cursor_t cursor = hist_ring_cursor(&s_ring, UINT32_MAX);
    hist_record_t batch[8];
    size_t n = 0, got;
    while ((got = hist_ring_read(&s_ring, &cursor, batch, 8)) > 0) {
        n += got;
    }
    TEST_ASSERT_EQUAL(HOLDS, n);
    TEST_ASSERT_LESS_THAN(HOLDS / 3, s_flash.reads);
}

void test_reopening_changes_nothing(void)
{
    for (uint32_t i = 0; i < 400; i++) {
        TEST_ASSERT_TRUE(append(i));
        hist_ring_t before = s_ring;
        TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
        TEST_ASSERT_EQUAL_UINT32(before.seq, s_ring.seq);
        TEST_ASSERT_EQUAL_UINT8(before.slot, s_ring.slot);
    }
    assert_holds_up_to(400, KEEPS);
}

void test_the_newest_slots(void)
{
    uint32_t numbers[HOLDS];
    append_all(0, 300);
    static const uint32_t SLOTS[] = { 0, 1, 46, 47, 127, 128, 173, 174, 300, 5000 };
    for (size_t s = 0; s < sizeof(SLOTS) / sizeof(SLOTS[0]); s++) {
        size_t n = read_from(hist_ring_cursor(&s_ring, SLOTS[s]), numbers, HOLDS);
        TEST_ASSERT_EQUAL(min(SLOTS[s], 300), n);
        if (n > 0) {
            TEST_ASSERT_EQUAL_UINT32(300 - n, numbers[0]);
            TEST_ASSERT_EQUAL_UINT32(299, numbers[n - 1]);
        }
    }
    TEST_ASSERT_EQUAL(HOLDS, read_from(hist_ring_cursor(&s_ring, UINT32_MAX - 1), numbers, HOLDS) +
                                 HOLDS - 300);
}

void test_erases_are_spread_evenly_and_stay_inside(void)
{
    append_all(0, 10000);
    unsigned least = UINT32_MAX, most = 0, total = 0;
    for (int i = GUARD; i < GUARD + SECTORS; i++) {
        least = s_flash.erases[i] < least ? s_flash.erases[i] : least;
        most = s_flash.erases[i] > most ? s_flash.erases[i] : most;
        total += s_flash.erases[i];
    }
    TEST_ASSERT_EQUAL(10000 / PER_SECTOR + 1, total); /* one erase per sector started */
    TEST_ASSERT_LESS_OR_EQUAL(1, most - least);
    TEST_ASSERT_EQUAL(0, s_flash.erases[0]);
    TEST_ASSERT_EQUAL(0, s_flash.erases[FLASH_SECTORS - 1]);
}

void test_junk_is_free_space(void)
{
    uint8_t before[FLASH_SIZE];
    new_flash(true);
    memcpy(before, s_flash.bytes, FLASH_SIZE);
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
    TEST_ASSERT_EQUAL_MEMORY(before, s_flash.bytes, FLASH_SIZE); /* opening changes nothing */
    assert_holds_up_to(0, 0);

    append_all(0, 1);
    TEST_ASSERT_EQUAL(1, s_flash.erases[GUARD]);
    TEST_ASSERT_EQUAL(0, s_flash.erases[GUARD + 1]); /* each sector when its turn comes */
    append_all(1, 999);
    assert_holds_up_to(1000, KEEPS);
    TEST_ASSERT_EQUAL_MEMORY(before, s_flash.bytes, BASE); /* the guards are as they were */
    TEST_ASSERT_EQUAL_MEMORY(&before[FLASH_SIZE - BASE], &s_flash.bytes[FLASH_SIZE - BASE], BASE);
}

void test_another_rings_sectors_are_free_space(void)
{
    append_all(0, 200);
    TEST_ASSERT_EQUAL(HIST_RING_OK, hist_ring_open(&s_ring, &FLASH, BASE, SECTORS, RING_ID + 1));
    assert_holds_up_to(0, 0);
    append_all(500, 3);
    assert_holds_up_to(503, 3);
}

void test_a_sector_is_where_its_number_says(void)
{
    /* A ring of three that is opened as a ring of two: sector numbers 4, 2 and 3 are
     * in its places 0, 1 and 2, and only number 2 is where a ring of two has it. */
    uint32_t numbers[HOLDS];
    append_all(0, 400);
    TEST_ASSERT_EQUAL(HIST_RING_OK, hist_ring_open(&s_ring, &FLASH, BASE, 2, RING_ID));
    size_t n = read_all(numbers);
    TEST_ASSERT_EQUAL(PER_SECTOR, n);
    TEST_ASSERT_EQUAL_UINT32(PER_SECTOR, numbers[0]);
    TEST_ASSERT_EQUAL_UINT32(2 * PER_SECTOR - 1, numbers[n - 1]);

    append_all(1000, 300);
    n = read_all(numbers);
    TEST_ASSERT_GREATER_OR_EQUAL(PER_SECTOR, n);
    TEST_ASSERT_EQUAL_UINT32(1299, numbers[n - 1]);
    for (size_t i = n - 100; i < n; i++) {
        TEST_ASSERT_EQUAL_UINT32(1300 - n + i, numbers[i]);
    }
}

void test_a_sector_that_lost_its_header_gives_nothing(void)
{
    /* Its records may be whole, but nothing says any more when they are from. */
    uint32_t numbers[HOLDS];
    append_all(0, HOLDS);                               /* sectors 1, 2, 3 */
    s_flash.bytes[BASE + HIST_SECTOR_SIZE + 9] &= 0xFE; /* the header of sector 2 */
    s_flash.bytes[BASE + HIST_SECTOR_SIZE + 9] ^= 0x02;
    size_t n = read_all(numbers);
    TEST_ASSERT_EQUAL(2 * PER_SECTOR, n);
    TEST_ASSERT_EQUAL_UINT32(PER_SECTOR - 1, numbers[PER_SECTOR - 1]);
    TEST_ASSERT_EQUAL_UINT32(2 * PER_SECTOR, numbers[PER_SECTOR]);
    hist_record_t newest;
    TEST_ASSERT_TRUE(hist_ring_newest(&s_ring, &newest));
    TEST_ASSERT_EQUAL_UINT32(HOLDS - 1, newest.minute);
}

/* Makes the header of the ring's sector `index` say another layout, checksum and all. */
static void set_layout(int index, uint8_t layout)
{
    uint8_t *header = &s_flash.bytes[BASE + index * HIST_SECTOR_SIZE];
    header[4] = layout;
    unsigned crc = crc16_arc(header, 30) ^ 0x4853u;
    header[30] = (uint8_t)crc;
    header[31] = (uint8_t)(crc >> 8);
}

/* Gives the ring's sector `index` another sequence number, checksum and all. */
static void set_sequence(int index, uint32_t seq)
{
    uint8_t *header = &s_flash.bytes[BASE + index * HIST_SECTOR_SIZE];
    for (int i = 0; i < 4; i++) {
        header[8 + i] = (uint8_t)(seq >> (8 * i));
    }
    unsigned crc = crc16_arc(header, 30) ^ 0x4853u;
    header[30] = (uint8_t)crc;
    header[31] = (uint8_t)(crc >> 8);
}

void test_a_sector_number_past_the_last_is_no_sector(void)
{
    uint32_t numbers[HOLDS];
    append_all(0, 10);
    set_sequence(0, HIST_SEQ_MAX + 3); /* the place is right for a ring of three */
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
    TEST_ASSERT_EQUAL(0, read_all(numbers));
    append_all(0, 5);
    assert_holds_up_to(5, 5);
}

void test_after_the_last_sector_number_nothing_is_written(void)
{
    uint8_t before[FLASH_SIZE];
    uint32_t numbers[HOLDS];
    append_all(0, PER_SECTOR);
    set_sequence(0, HIST_SEQ_MAX);
    memcpy(before, s_flash.bytes, FLASH_SIZE);
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
    TEST_ASSERT_EQUAL(PER_SECTOR, read_all(numbers));
    TEST_ASSERT_FALSE(append(PER_SECTOR));
    TEST_ASSERT_EQUAL_MEMORY(before, s_flash.bytes, FLASH_SIZE);
    TEST_ASSERT_EQUAL(PER_SECTOR, read_all(numbers));
}

void test_a_layout_it_doesnt_know_is_left_alone(void)
{
    uint8_t before[FLASH_SIZE];
    uint32_t numbers[HOLDS];
    append_all(0, 200);
    set_layout(1, HIST_LAYOUT + 1);
    memcpy(before, s_flash.bytes, FLASH_SIZE);

    TEST_ASSERT_EQUAL(HIST_RING_FOREIGN, open_ring());
    TEST_ASSERT_FALSE(append(200));
    TEST_ASSERT_EQUAL(0, read_all(numbers));
    hist_record_t r;
    TEST_ASSERT_FALSE(hist_ring_newest(&s_ring, &r));
    TEST_ASSERT_EQUAL_MEMORY(before, s_flash.bytes, FLASH_SIZE);

    set_layout(1, HIST_LAYOUT); /* and nothing was lost */
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
    assert_holds_up_to(200, 200);
}

void test_a_write_that_doesnt_stick_goes_to_the_next_slot(void)
{
    append_all(0, 10);
    s_flash.spoil_n = 1;
    append_all(10, 1);
    s_flash.spoil_n = 2;
    append_all(11, 1);
    append_all(12, 200);
    assert_holds_up_to(212, 212);
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
    assert_holds_up_to(212, 212);
}

void test_it_gives_up_after_three_slots(void)
{
    append_all(0, 10);
    s_flash.spoil_n = HIST_WRITE_TRIES;
    TEST_ASSERT_FALSE(append(10));
    TEST_ASSERT_EQUAL(0, s_flash.spoil_n);
    append_all(10, 5); /* and goes on when the next record is due */
    assert_holds_up_to(15, 15);
}

void test_a_header_that_doesnt_stick_is_tried_again(void)
{
    append_all(0, PER_SECTOR);
    s_flash.spoil_n = 1; /* the header of the second sector */
    TEST_ASSERT_FALSE(append(PER_SECTOR));
    append_all(PER_SECTOR, 100);
    assert_holds_up_to(PER_SECTOR + 100, PER_SECTOR + 100);
}

void test_a_reader_is_not_confused_by_appends(void)
{
    uint32_t numbers[HOLDS];
    append_all(0, 300);
    hist_cursor_t cursor = hist_ring_cursor(&s_ring, UINT32_MAX);
    hist_record_t first[5];
    TEST_ASSERT_EQUAL(5, hist_ring_read(&s_ring, &cursor, first, 5));
    TEST_ASSERT_EQUAL_UINT32(4, first[4].minute);

    append_all(300, 300); /* the sector the cursor was in is started anew, twice over */
    size_t n = read_from(cursor, numbers, HOLDS);
    TEST_ASSERT_GREATER_OR_EQUAL(KEEPS, n);
    TEST_ASSERT_EQUAL_UINT32(599, numbers[n - 1]);
    for (size_t i = 0; i < n; i++) {
        TEST_ASSERT_EQUAL_UINT32(600 - n + i, numbers[i]);
    }
}

void test_a_reader_that_is_only_a_little_behind_loses_nothing(void)
{
    uint32_t numbers[HOLDS];
    append_all(0, 300);
    hist_cursor_t cursor = hist_ring_cursor(&s_ring, 10);
    append_all(300, 20);
    TEST_ASSERT_EQUAL(30, read_from(cursor, numbers, HOLDS));
    TEST_ASSERT_EQUAL_UINT32(290, numbers[0]);
}

/* Appends until the power goes; returns how many records were written whole. */
static uint32_t append_until_the_cut(uint32_t from, uint32_t up_to)
{
    for (uint32_t i = from; i < up_to; i++) {
        if (!append(i)) {
            TEST_ASSERT_FALSE_MESSAGE(s_flash.on, "an append failed with the power on");
            return i;
        }
    }
    return up_to;
}

/* After a cut while record `finished` was being written (or the sector before it
 * started): everything finished before is there, in order, except what was in the
 * sector being erased; the record in flight may be there too; nothing else is. */
static uint32_t assert_survived(uint32_t finished)
{
    uint32_t numbers[HOLDS];
    power_on();
    TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
    size_t n = read_all(numbers);
    uint32_t next = finished;
    if (n > 0 && numbers[n - 1] == finished) {
        next = finished + 1; /* the cut came after its last byte */
    }
    TEST_ASSERT_GREATER_OR_EQUAL(min(finished, KEEPS), n - (next - finished));
    for (size_t i = 0; i < n; i++) {
        TEST_ASSERT_EQUAL_UINT32(next - n + i, numbers[i]);
    }
    return next;
}

void test_a_power_cut_at_every_byte_of_every_write(void)
{
    const uint32_t RECORDS = 300;
    bool wrote_everything = false;

    for (long cut = 0; !wrote_everything; cut++) {
        new_flash(false);
        TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
        s_flash.write_bytes_left = cut;
        uint32_t finished = append_until_the_cut(0, RECORDS);
        if (s_flash.on) {
            TEST_ASSERT_GREATER_THAN(RECORDS * HIST_RECORD_SIZE, cut);
            wrote_everything = true; /* before the cut came */
            continue;
        }
        uint32_t next = assert_survived(finished);

        /* The power goes again while it picks up. */
        if (cut % 7 == 0) {
            s_flash.write_bytes_left = cut % 80;
            uint32_t again = append_until_the_cut(next, next + 4);
            if (!s_flash.on) {
                next = assert_survived(again);
            }
        }
        append_all(next, 3);
        assert_holds_up_to(next + 3, min(next + 3, KEEPS));
    }
}

void test_a_power_cut_inside_every_erase(void)
{
    const uint32_t RECORDS = 700; /* six sectors started: the ring goes round */
    for (long erase = 0; erase <= RECORDS / PER_SECTOR; erase++) {
        for (int kind = 0; kind < ERASE_CUT_KINDS; kind++) {
            for (int twice = 0; twice < 2; twice++) {
                new_flash(kind % 2 == 1);
                TEST_ASSERT_EQUAL(HIST_RING_OK, open_ring());
                s_flash.erases_left = erase;
                s_flash.erase_cut = (erase_cut_t)kind;
                uint32_t finished = append_until_the_cut(0, RECORDS);
                TEST_ASSERT_FALSE(s_flash.on);
                uint32_t next = assert_survived(finished);
                if (twice) { /* and again in the erase that makes up for it */
                    s_flash.erases_left = 0;
                    s_flash.erase_cut = (erase_cut_t)((kind + 1) % ERASE_CUT_KINDS);
                    TEST_ASSERT_FALSE(append(next));
                    next = assert_survived(next);
                }
                append_all(next, 300);
                assert_holds_up_to(next + 300, KEEPS);
            }
        }
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_an_empty_ring);
    RUN_TEST(test_records_come_back_in_order);
    RUN_TEST(test_it_keeps_what_it_says);
    RUN_TEST(test_a_whole_ring_takes_few_reads);
    RUN_TEST(test_reopening_changes_nothing);
    RUN_TEST(test_the_newest_slots);
    RUN_TEST(test_erases_are_spread_evenly_and_stay_inside);
    RUN_TEST(test_junk_is_free_space);
    RUN_TEST(test_another_rings_sectors_are_free_space);
    RUN_TEST(test_a_sector_is_where_its_number_says);
    RUN_TEST(test_a_sector_that_lost_its_header_gives_nothing);
    RUN_TEST(test_a_sector_number_past_the_last_is_no_sector);
    RUN_TEST(test_after_the_last_sector_number_nothing_is_written);
    RUN_TEST(test_a_layout_it_doesnt_know_is_left_alone);
    RUN_TEST(test_a_write_that_doesnt_stick_goes_to_the_next_slot);
    RUN_TEST(test_it_gives_up_after_three_slots);
    RUN_TEST(test_a_header_that_doesnt_stick_is_tried_again);
    RUN_TEST(test_a_reader_is_not_confused_by_appends);
    RUN_TEST(test_a_reader_that_is_only_a_little_behind_loses_nothing);
    RUN_TEST(test_a_power_cut_at_every_byte_of_every_write);
    RUN_TEST(test_a_power_cut_inside_every_erase);
    return UNITY_END();
}
