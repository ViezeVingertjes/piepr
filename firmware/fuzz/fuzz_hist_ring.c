/* libFuzzer harness: a ring opened, read and appended to on any flash contents.
 * Run: fuzz/run.sh hist_ring */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "crc16.h"
#include "hist_ring.h"
#include "hist_time.h"

#define SECTORS    3
#define FLASH_SIZE (SECTORS * HIST_SECTOR_SIZE)
#define RING_ID    1
#define MOST       (SECTORS * HIST_RECORDS_PER_SECTOR)
#define KEEPS      ((SECTORS - 1) * HIST_RECORDS_PER_SECTOR)
#define MARK       40000000u /* the minute of the first record this harness appends */

static uint8_t s_flash[FLASH_SIZE];

static bool flash_read(void *ctx, uint32_t offset, void *out, size_t len)
{
    (void)ctx;
    assert(offset <= FLASH_SIZE && len <= FLASH_SIZE - offset);
    memcpy(out, &s_flash[offset], len);
    return true;
}

static bool flash_write(void *ctx, uint32_t offset, const void *data, size_t len)
{
    (void)ctx;
    const uint8_t *bytes = data;
    assert(offset <= FLASH_SIZE && len <= FLASH_SIZE - offset);
    for (size_t i = 0; i < len; i++) {
        s_flash[offset + i] &= bytes[i]; /* flash only clears bits */
    }
    return true;
}

static bool flash_erase(void *ctx, uint32_t offset)
{
    (void)ctx;
    assert(offset % HIST_SECTOR_SIZE == 0 && offset < FLASH_SIZE);
    memset(&s_flash[offset], 0xFF, HIST_SECTOR_SIZE);
    return true;
}

static const hist_flash_t FLASH = { flash_read, flash_write, flash_erase, NULL };

typedef struct {
    const uint8_t *data;
    size_t size;
} input_t;

/* The next `n` bytes of the input, zeros once it runs out. */
static void take(input_t *in, void *out, size_t n)
{
    size_t have = n < in->size ? n : in->size;
    memset(out, 0, n);
    memcpy(out, in->data, have);
    in->data += have;
    in->size -= have;
}

static uint32_t take_u32(input_t *in)
{
    uint32_t v;
    take(in, &v, sizeof(v));
    return v;
}

static uint8_t take_u8(input_t *in)
{
    uint8_t v;
    take(in, &v, 1);
    return v;
}

/* Any record that can be on flash. */
static hist_record_t take_record(input_t *in)
{
    uint32_t f[8];
    uint8_t b[3];
    take(in, f, sizeof(f));
    take(in, b, sizeof(b));
    return (hist_record_t){
        .minute = f[0] % HIST_TIME_END,
        .summer = b[0] & 1,
        .gas_age = b[0] >> 4,
        .delivered_wh = { { f[1], b[1] & 1 }, { f[2], b[1] & 2 } },
        .returned_wh = { { f[3], b[1] & 4 }, { f[4], b[1] & 8 } },
        .gas_l = { f[5], b[1] & 16 },
        .lowest_w = { f[6] % (HIST_POWER_MAX + 1), b[1] & 32 },
        .peak_w = { f[7] % (HIST_POWER_MAX + 1), b[1] & 64 },
        .new_series = b[1] & 128,
        .meter = b[2],
    };
}

/* A sector header with a right checksum and anything in it; mostly this ring's. */
static void put_header(input_t *in)
{
    uint8_t f[3];
    take(in, f, sizeof(f));
    uint32_t seq = take_u32(in);
    if (f[0] & 0x80) {
        seq %= 16; /* small numbers meet each other */
    }
    uint8_t *h = &s_flash[(f[0] % SECTORS) * HIST_SECTOR_SIZE];
    memset(h, 0, HIST_RECORD_SIZE);
    memcpy(h, "PHIS", 4);
    h[4] = (f[1] & 7) == 0 ? (uint8_t)(f[1] >> 3) : HIST_LAYOUT;
    h[5] = (f[2] & 7) == 0 ? (uint8_t)(f[2] >> 3) : RING_ID;
    h[6] = (f[1] & 0x80) && (f[2] & 0x80) ? 48 : HIST_RECORD_SIZE;
    for (int i = 0; i < 4; i++) {
        h[8 + i] = (uint8_t)(seq >> (8 * i));
    }
    unsigned crc = crc16_arc(h, 30) ^ 0x4853u;
    h[30] = (uint8_t)crc;
    h[31] = (uint8_t)(crc >> 8);
}

/* Records in slots of a sector, from a slot on. */
static void put_records(input_t *in)
{
    uint8_t f[3];
    take(in, f, sizeof(f));
    unsigned slot = 1 + f[1] % HIST_RECORDS_PER_SECTOR;
    for (unsigned n = f[2] & 0x80 ? HIST_RECORDS_PER_SECTOR : 1 + f[2] % 4;
         n > 0 && slot <= HIST_RECORDS_PER_SECTOR; n--, slot++) {
        const hist_record_t r = take_record(in);
        hist_record_pack(&r,
                         &s_flash[(f[0] % SECTORS) * HIST_SECTOR_SIZE + slot * HIST_RECORD_SIZE]);
    }
}

/* Any bytes anywhere. */
static void put_bytes(input_t *in)
{
    size_t offset = take_u32(in) % FLASH_SIZE, n = take_u8(in) % 65;
    take(in, &s_flash[offset], n < FLASH_SIZE - offset ? n : FLASH_SIZE - offset);
}

static size_t read_from(const hist_ring_t *ring, hist_cursor_t cursor, hist_record_t *out)
{
    size_t n = 0, got;
    while ((got = hist_ring_read(ring, &cursor, &out[n], 7)) > 0) {
        n += got;
        assert(n <= MOST);
    }
    return n;
}

static bool same(const hist_record_t *a, const hist_record_t *b)
{
    uint8_t x[HIST_RECORD_SIZE], y[HIST_RECORD_SIZE];
    hist_record_pack(a, x);
    hist_record_pack(b, y);
    return memcmp(x, y, sizeof(x)) == 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static hist_record_t all[MOST + 7], some[MOST + 7];
    static uint8_t before[FLASH_SIZE];
    input_t in = { data, size };
    const uint32_t appends = take_u32(&in) % 600;
    const uint32_t slots = take_u32(&in) % (2 * MOST);

    memset(s_flash, 0xFF, FLASH_SIZE);
    for (int ops = 0; ops < 64 && in.size > 0; ops++) {
        switch (take_u8(&in) % 3) {
        case 0:
            put_header(&in);
            break;
        case 1:
            put_records(&in);
            break;
        default:
            put_bytes(&in);
        }
    }
    memcpy(before, s_flash, FLASH_SIZE);

    /* Opening and reading change nothing and give no more than fits. */
    hist_ring_t ring;
    hist_record_t newest;
    hist_ring_status_t status = hist_ring_open(&ring, &FLASH, 0, SECTORS, RING_ID);
    assert(status == HIST_RING_OK || status == HIST_RING_FOREIGN);
    size_t n = read_from(&ring, hist_ring_cursor(&ring, UINT32_MAX), all);
    bool has_newest = hist_ring_newest(&ring, &newest);
    assert(has_newest == (n > 0));
    assert(n == 0 || same(&newest, &all[n - 1]));
    size_t tail = read_from(&ring, hist_ring_cursor(&ring, slots), some);
    assert(tail <= slots && tail <= n);
    for (size_t i = 0; i < tail; i++) {
        assert(same(&some[i], &all[n - tail + i]));
    }
    assert(memcmp(before, s_flash, FLASH_SIZE) == 0);

    /* A ring that is left alone takes nothing and gives nothing. */
    const hist_record_t one = { .minute = MARK, .delivered_wh = { { 1, true } } };
    if (status != HIST_RING_OK) {
        assert(n == 0 && !hist_ring_append(&ring, &one));
        assert(memcmp(before, s_flash, FLASH_SIZE) == 0);
        return 0;
    }

    /* Whatever was there, what is appended is there afterwards, in order. */
    for (uint32_t i = 0; i < appends; i++) {
        const hist_record_t r = { .minute = MARK + i, .delivered_wh = { { i, true } } };
        if (!hist_ring_append(&ring, &r)) {
            assert(ring.seq == HIST_SEQ_MAX); /* the only way it can't go on */
            return 0;
        }
    }
    size_t m = read_from(&ring, hist_ring_cursor(&ring, UINT32_MAX), all);
    size_t ours = appends < KEEPS ? appends : KEEPS;
    assert(m >= ours);
    for (size_t i = 0; i < ours; i++) {
        assert(all[m - 1 - i].minute == MARK + appends - 1 - i);
    }

    /* And a start finds the same place. */
    hist_ring_t again;
    assert(hist_ring_open(&again, &FLASH, 0, SECTORS, RING_ID) == HIST_RING_OK);
    assert(again.seq == ring.seq && again.slot == ring.slot);
    return 0;
}
