/* libFuzzer harness: any run of telegrams' values into the history's keeper and
 * the minutes, on a flash that sometimes takes no writes.
 * Run: fuzz/run.sh hist_keeper */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hist_keeper.h"
#include "hist_minutes.h"
#include "hist_time.h"

#define FLASH_SIZE (HIST_SECTORS * HIST_SECTOR_SIZE)

static uint8_t s_flash[FLASH_SIZE];
static bool s_broken;
static uint32_t s_writes; /* writes that reached the flash */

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
    if (s_broken) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        s_flash[offset + i] &= bytes[i];
    }
    s_writes++;
    return true;
}

static bool flash_erase(void *ctx, uint32_t offset)
{
    (void)ctx;
    assert(offset % HIST_SECTOR_SIZE == 0 && offset < FLASH_SIZE);
    if (s_broken) {
        return false;
    }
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

/* The most writes the budgets allow in `up_s` seconds after a start: a try is at
 * most a wipe, a header and a record. */
static uint64_t most_writes(uint32_t up_s)
{
    static const uint32_t HALF_PERIOD_S[HIST_RINGS] = { 450, 1800, 43200 };
    uint64_t tries = HIST_RINGS * (HIST_BUDGET_ROOM + (uint64_t)up_s / 43200); /* new series */
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        tries += HIST_BUDGET_ROOM + up_s / HALF_PERIOD_S[ring];
    }
    return tries * 3;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static hist_keeper_t keeper;
    static hist_minutes_t minutes;
    static hist_minute_t finished[HIST_MINUTES];
    input_t in = { data, size };
    uint32_t clock = 14000000, second = 0, uptime = take_u32(&in), started = uptime;
    uint32_t wh[4] = { 1000, 2000, 3000, 4000 }, gas = 5000;
    uint64_t allowed = 0; /* by the starts before this one */

    memset(s_flash, 0xFF, FLASH_SIZE);
    memset(&minutes, 0, sizeof(minutes));
    s_broken = false;
    s_writes = 0;
    bool open = hist_keeper_open(&keeper, &FLASH, uptime);
    assert(open);

    while (in.size > 0) {
        uint8_t f[10];
        take(&in, f, sizeof(f));
        const uint8_t flags = f[0];

        /* The meter's clock: on by seconds, or anywhere. */
        if (flags & 1) {
            clock += (uint32_t)(int32_t)(int8_t)f[1];
        } else if ((flags & 2) && f[1] == 0) {
            clock = take_u32(&in);
        } else {
            second += f[1] % 61;
            clock += second / 60;
            second %= 60;
        }
        clock %= HIST_TIME_END;

        /* The counters: on by a little, or anything. */
        for (int i = 0; i < 4; i++) {
            wh[i] += f[2 + i] & 0x0F;
        }
        gas += f[6] & 0x0F;
        if ((flags & 4) && f[6] >> 4 == 0) {
            wh[f[2] >> 6] = take_u32(&in);
        }
        if ((flags & 8) && f[6] >> 4 == 1) {
            gas = take_u32(&in);
        }

        p1_values_t v = {
            .delivered_wh = { { wh[0], f[7] & 1 }, { wh[1], f[7] & 2 } },
            .returned_wh = { { wh[2], f[7] & 4 }, { wh[3], f[7] & 8 } },
            .gas_l = { gas, f[7] & 16 },
            .power_delivered_w = { take_u32(&in) >> (f[8] & 31), f[7] & 32 },
            .power_returned_w = { f[8], f[7] & 64 },
        };
        hist_time_civil(clock, &v.time);
        v.time.second = (uint8_t)second;
        v.time.summer = flags & 16;
        v.time.present = (f[7] & 128) == 0 || f[9] != 0;
        hist_time_civil((clock - f[9] % 100) % HIST_TIME_END, &v.gas_time);
        v.gas_time.summer = flags & 32;
        v.gas_time.present = f[9] != 255;

        uptime += (flags & 64) ? (uint32_t)f[9] * 600 : f[9] % 16;
        if ((flags & 128) && f[8] == 0) {
            s_broken = !s_broken;
        }
        if ((flags & 128) && f[8] == 1) { /* a restart */
            allowed += most_writes(uptime - started);
            started = uptime;
            hist_keeper_open(&keeper, &FLASH, uptime);
        }

        hist_record_t reading;
        const uint8_t meter =
            hist_record_meter(f[3] >> 7 ? "ISK5\\2M550T-1013" : "X", v.delivered_wh[0]);
        if (hist_record_from_values(&v, (flags & 2) && f[1] == 1 ? meter : 7, &reading)) {
            assert(reading.minute < HIST_TIME_END || clock == HIST_TIME_END - 1);
            if (reading.minute < HIST_TIME_END) {
                hist_kept_t kept = hist_keeper_keep(&keeper, &reading, uptime);
                assert(kept.counts ||
                       (!kept.new_series && !kept.no_room && !kept.failed && kept.written == 0));
                assert(!kept.failed || s_broken);
                for (int ring = 0; ring < HIST_RINGS; ring++) {
                    hist_record_t newest;
                    if (kept.written & (1u << ring)) { /* what was written is the reading */
                        assert(hist_ring_newest(&keeper.ring[ring], &newest));
                        assert(newest.meter == reading.meter && newest.summer == reading.summer);
                        assert(newest.minute - reading.minute <= 1);
                        assert(newest.gas_l.present == reading.gas_l.present);
                        assert(!newest.gas_l.present || newest.gas_l.value == reading.gas_l.value);
                    }
                }
            }
        }
        assert(s_writes <= allowed + most_writes(uptime - started));

        hist_minutes_add(&minutes, &v);
        size_t n = hist_minutes_get(&minutes, finished);
        assert(n <= HIST_MINUTES);
        for (size_t i = 1; i < n; i++) {
            assert(hist_time_instant(finished[i].minute, finished[i].summer) >
                   hist_time_instant(finished[i - 1].minute, finished[i - 1].summer));
        }
    }
    return 0;
}
