#include "hist_record.h"

#include <string.h>

#include "hist_bytes.h"
#include "hist_time.h"

#define MINUTE_BITS  27
#define MINUTE_MASK  ((1u << MINUTE_BITS) - 1)
#define SUMMER_BIT   (1u << MINUTE_BITS)
#define AGE_SHIFT    28
#define COUNTERS     5
#define HAS_LOWEST   (1u << 5)
#define HAS_PEAK     (1u << 6)
#define NEW_SERIES   (1u << 7)
#define CRC_SEED     0x5049u
#define GAS_STEP_MIN 5

/* The five counters in the order of the layout. */
static void counters(const hist_record_t *r, const p1_num_t *out[COUNTERS])
{
    out[0] = &r->delivered_wh[0];
    out[1] = &r->delivered_wh[1];
    out[2] = &r->returned_wh[0];
    out[3] = &r->returned_wh[1];
    out[4] = &r->gas_l;
}

static uint32_t capped(p1_num_t n)
{
    return n.value > HIST_POWER_MAX ? HIST_POWER_MAX : n.value;
}

void hist_record_pack(const hist_record_t *r, uint8_t out[HIST_RECORD_SIZE])
{
    const p1_num_t *c[COUNTERS];
    counters(r, c);
    unsigned age = r->gas_age > HIST_GAS_AGE_UNKNOWN ? HIST_GAS_AGE_UNKNOWN : r->gas_age;
    uint32_t has = (r->lowest_w.present ? HAS_LOWEST : 0) | (r->peak_w.present ? HAS_PEAK : 0) |
                   (r->new_series ? NEW_SERIES : 0);

    put_u32(out, (r->minute & MINUTE_MASK) | (r->summer ? SUMMER_BIT : 0) | age << AGE_SHIFT);
    for (unsigned i = 0; i < COUNTERS; i++) {
        put_u32(out + 4 + 4 * i, c[i]->present ? c[i]->value : 0);
        has |= c[i]->present ? 1u << i : 0;
    }
    put_u16(out + 24, r->lowest_w.present ? capped(r->lowest_w) : 0);
    put_u16(out + 26, r->peak_w.present ? capped(r->peak_w) : 0);
    out[28] = (uint8_t)has;
    out[29] = r->meter;
    put_u16(out + HIST_CRC_AT, slot_checksum(out, CRC_SEED));
}

hist_slot_t hist_record_unpack(const uint8_t in[HIST_RECORD_SIZE], hist_record_t *out)
{
    if (slot_is_empty(in)) {
        return HIST_SLOT_EMPTY;
    }
    uint32_t time = get_u32(in);
    unsigned has = in[28];
    if (get_u16(in + HIST_CRC_AT) != slot_checksum(in, CRC_SEED) ||
        (time & MINUTE_MASK) >= HIST_TIME_END || (has & ((1u << COUNTERS) - 1)) == 0) {
        return HIST_SLOT_DAMAGED;
    }
    *out = (hist_record_t){
        .minute = time & MINUTE_MASK,
        .summer = (time & SUMMER_BIT) != 0,
        .gas_age = (uint8_t)(time >> AGE_SHIFT),
        .delivered_wh = { { get_u32(in + 4), (has & 1u) != 0 },
                          { get_u32(in + 8), (has & 2u) != 0 } },
        .returned_wh = { { get_u32(in + 12), (has & 4u) != 0 },
                         { get_u32(in + 16), (has & 8u) != 0 } },
        .gas_l = { get_u32(in + 20), (has & 16u) != 0 },
        .lowest_w = { get_u16(in + 24), (has & HAS_LOWEST) != 0 },
        .peak_w = { get_u16(in + 26), (has & HAS_PEAK) != 0 },
        .new_series = (has & NEW_SERIES) != 0,
        .meter = in[29],
    };
    return HIST_SLOT_RECORD;
}

uint8_t hist_record_meter(const char *name, p1_num_t equipment)
{
    unsigned sum = crc16_arc((const uint8_t *)name, strlen(name));
    if (equipment.present) {
        sum ^= equipment.value;
    }
    return (uint8_t)(sum ^ sum >> 8);
}

/* How many steps of five minutes the gas reading is behind the record. */
static uint8_t gas_age(const hist_record_t *r, const p1_time_t *gas_time)
{
    if (!gas_time->present) {
        return HIST_GAS_AGE_UNKNOWN;
    }
    int64_t gas = hist_time_instant(hist_time_minutes(gas_time), gas_time->summer);
    int64_t age = hist_record_instant(r) / GAS_STEP_MIN - gas / GAS_STEP_MIN;
    return age < 0 || age > HIST_GAS_AGE_UNKNOWN ? HIST_GAS_AGE_UNKNOWN : (uint8_t)age;
}

bool hist_record_from_values(const p1_values_t *v, uint8_t meter, hist_record_t *out)
{
    if (!v->time.present ||
        !(v->delivered_wh[0].present || v->delivered_wh[1].present || v->returned_wh[0].present ||
          v->returned_wh[1].present || v->gas_l.present)) {
        return false;
    }
    uint32_t minute = hist_time_minutes(&v->time);
    if (minute % HIST_QUARTER_MIN == 0 && v->time.second >= HIST_QUARTER_GRACE_S) {
        minute++;
    }
    *out = (hist_record_t){
        .minute = minute,
        .summer = v->time.summer,
        .delivered_wh = { v->delivered_wh[0], v->delivered_wh[1] },
        .returned_wh = { v->returned_wh[0], v->returned_wh[1] },
        .gas_l = v->gas_l,
        .meter = meter,
    };
    out->gas_age = v->gas_l.present ? gas_age(out, &v->gas_time) : HIST_GAS_AGE_UNKNOWN;
    return true;
}

int64_t hist_record_instant(const hist_record_t *r)
{
    return hist_time_instant(r->minute, r->summer);
}

bool hist_record_gas_minute(const hist_record_t *r, uint32_t *minute)
{
    uint32_t back = (uint32_t)r->gas_age * GAS_STEP_MIN;
    uint32_t step = r->minute - r->minute % GAS_STEP_MIN;
    if (!r->gas_l.present || r->gas_age >= HIST_GAS_AGE_UNKNOWN || step < back) {
        return false;
    }
    *minute = step - back;
    return true;
}
