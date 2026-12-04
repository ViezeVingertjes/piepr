#include "hist_day.h"

#include "hist_time.h"

void hist_day_init(hist_day_t *d, uint32_t day)
{
    *d = (hist_day_t){ .day = day };
}

/* Adds what a counter that both records have rose by; false when it fell. */
static bool add_rise(p1_num_t from, p1_num_t to, uint64_t *sum, bool *any)
{
    if (!from.present || !to.present) {
        return true;
    }
    if (to.value < from.value) {
        return false;
    }
    *sum += to.value - from.value;
    *any = true;
    return true;
}

void hist_day_add(hist_day_t *d, const hist_record_t *record)
{
    const hist_record_t start = d->prev;
    const bool had_start = d->has_prev;
    d->prev = *record;
    d->has_prev = true;
    if (!had_start || record->new_series || start.minute / HIST_DAY_MIN != d->day ||
        start.minute % HIST_QUARTER_MIN != 0 || record->minute % HIST_QUARTER_MIN != 0 ||
        hist_record_instant(record) - hist_record_instant(&start) != HIST_QUARTER_MIN) {
        return;
    }
    uint64_t used = 0, returned = 0;
    bool any_used = false, any_returned = false;
    for (int tariff = 0; tariff < 2; tariff++) {
        if (!add_rise(start.delivered_wh[tariff], record->delivered_wh[tariff], &used, &any_used) ||
            !add_rise(start.returned_wh[tariff], record->returned_wh[tariff], &returned,
                      &any_returned)) {
            return;
        }
    }
    if (!any_used) {
        return;
    }
    uint64_t watts = used * (60 / HIST_QUARTER_MIN);
    uint32_t w = watts > HIST_POWER_MAX ? HIST_POWER_MAX : (uint32_t)watts;
    if (!d->peak_w.present || w > d->peak_w.value) {
        d->peak_w = (p1_num_t){ w, true };
    }
    uint32_t end = record->minute % HIST_DAY_MIN;
    if (end >= HIST_NIGHT_FIRST_END && end <= HIST_NIGHT_LAST_END && returned == 0 &&
        (!d->lowest_w.present || w < d->lowest_w.value)) {
        d->lowest_w = (p1_num_t){ w, true };
    }
}
