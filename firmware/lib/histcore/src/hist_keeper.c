#include "hist_keeper.h"

#include "hist_time.h"

#include "hist_day.h"

#define SERIES_PERIOD_S 86400 /* the budget for new series: one more every 12 hours */
#define READ_AT_A_TIME  8

/* Where each ring is, how far apart its records are, and how often one is due. */
static const struct {
    uint8_t first_sector, sectors, id;
    uint32_t minutes;
} RINGS[HIST_RINGS] = {
    [HIST_QUARTERS] = { 0, 3, 1, HIST_QUARTER_MIN },
    [HIST_HOURS] = { 3, 3, 2, 60 },
    [HIST_DAYS] = { 6, 2, 3, HIST_DAY_MIN },
};

static bool usable(const hist_keeper_t *k, int ring)
{
    return k->ring[ring].status == HIST_RING_OK;
}

bool hist_keeper_open(hist_keeper_t *k, const hist_flash_t *flash, uint32_t now_s)
{
    *k = (hist_keeper_t){ 0 };
    bool any = false;
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        hist_ring_open(&k->ring[ring], flash, RINGS[ring].first_sector * HIST_SECTOR_SIZE,
                       RINGS[ring].sectors, RINGS[ring].id);
        hist_budget_init(&k->budget[ring], RINGS[ring].minutes * 60, now_s);
        if (!usable(k, ring)) {
            continue;
        }
        any = true;
        k->has_newest[ring] = hist_ring_newest(&k->ring[ring], &k->newest[ring]);
        if (k->has_newest[ring] && !k->has_last) {
            k->last = k->newest[ring];
            k->has_last = true;
        }
    }
    hist_budget_init(&k->series, SERIES_PERIOD_S, now_s);
    return any;
}

typedef enum { RISE_FINE, RISE_TOO_MUCH, RISE_FELL } rise_t;

/* How a counter that both readings have went, when it may be `most` higher. */
static rise_t rise(p1_num_t from, p1_num_t to, uint64_t most)
{
    if (!from.present || !to.present) {
        return RISE_FINE;
    }
    if (to.value < from.value) {
        return RISE_FELL;
    }
    return to.value - from.value > most ? RISE_TOO_MUCH : RISE_FINE;
}

/* The worst of the four electricity counters over `minutes`. */
static rise_t electricity(const hist_record_t *from, const hist_record_t *to, int64_t minutes)
{
    uint64_t most = (uint64_t)(minutes > 0 ? minutes : 0) * HIST_WH_PER_MINUTE + HIST_WH_SLACK;
    rise_t worst = RISE_FINE;
    for (int tariff = 0; tariff < 2; tariff++) {
        rise_t delivered = rise(from->delivered_wh[tariff], to->delivered_wh[tariff], most);
        rise_t returned = rise(from->returned_wh[tariff], to->returned_wh[tariff], most);
        worst = delivered > worst ? delivered : worst;
        worst = returned > worst ? returned : worst;
    }
    return worst;
}

/* A telegram counts when it fits the one before it. */
static bool fits(const hist_record_t *before, const hist_record_t *now)
{
    int64_t minutes = hist_record_instant(now) - hist_record_instant(before);
    return now->meter == before->meter && minutes >= 0 && minutes <= HIST_FIT_MINUTES &&
           electricity(before, now, minutes) == RISE_FINE &&
           rise(before->gas_l, now->gas_l, HIST_GAS_FIT_L) == RISE_FINE;
}

typedef enum { GO_ON, WAIT, NEW_SERIES } verdict_t;

static verdict_t judge(const hist_keeper_t *k, const hist_record_t *now)
{
    if (!k->has_last) {
        return NEW_SERIES;
    }
    int64_t minutes = hist_record_instant(now) - hist_record_instant(&k->last);
    rise_t electric = electricity(&k->last, now, minutes);
    if (now->meter != k->last.meter || minutes < -HIST_BEHIND_MINUTES || electric == RISE_FELL) {
        return NEW_SERIES;
    }
    if (minutes < 0) {
        return WAIT;
    }
    /* After the clock was behind it says less time went by than did. */
    return electric == RISE_TOO_MUCH && !k->behind ? NEW_SERIES : GO_ON;
}

/* `now` is in another quarter-hour, hour or day than the ring's newest record. */
static bool another_period(int ring, const hist_record_t *newest, const hist_record_t *now)
{
    return now->minute / RINGS[ring].minutes != newest->minute / RINGS[ring].minutes ||
           (ring != HIST_DAYS && now->summer != newest->summer);
}

/* Standby and peak of the day before `day`'s, from the quarters ring. */
static void day_figures(const hist_keeper_t *k, hist_record_t *day)
{
    if (!usable(k, HIST_QUARTERS) || day->minute < HIST_DAY_MIN) {
        return;
    }
    hist_day_t figures;
    hist_day_init(&figures, day->minute / HIST_DAY_MIN - 1);
    hist_cursor_t cursor = hist_ring_cursor(&k->ring[HIST_QUARTERS], UINT32_MAX);
    hist_record_t quarters[READ_AT_A_TIME];
    size_t n;
    while ((n = hist_ring_read(&k->ring[HIST_QUARTERS], &cursor, quarters, READ_AT_A_TIME)) > 0) {
        for (size_t i = 0; i < n; i++) {
            hist_day_add(&figures, &quarters[i]);
        }
    }
    day->lowest_w = figures.lowest_w;
    day->peak_w = figures.peak_w;
}

hist_kept_t hist_keeper_keep(hist_keeper_t *k, const hist_record_t *reading, uint32_t now_s)
{
    hist_kept_t kept = { .counts = k->has_prev && fits(&k->prev, reading) };
    k->prev = *reading;
    k->has_prev = true;
    if (!kept.counts) {
        return kept;
    }
    bool any = false;
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        any = any || usable(k, ring);
    }
    if (!any) {
        return kept;
    }

    hist_record_t record = *reading;
    switch (judge(k, reading)) {
    case WAIT:
        k->behind = true;
        return kept;
    case NEW_SERIES:
        if (!hist_budget_take(&k->series, now_s)) {
            kept.no_room = true;
            return kept;
        }
        kept.new_series = true;
        k->last = *reading;
        k->has_last = true;
        k->behind = false;
        for (int ring = 0; ring < HIST_RINGS; ring++) {
            k->owed[ring] = usable(k, ring);
        }
        break;
    case GO_ON:
        if (k->behind && record.minute % HIST_QUARTER_MIN == 0) {
            record.minute++; /* it may hold more than its quarter: not on the quarter-hour */
        }
        break;
    }

    bool finest = true; /* the first ring it can use: its record ends the time behind */
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        if (!usable(k, ring)) {
            continue;
        }
        bool ends_behind = finest;
        finest = false;
        if (!(k->owed[ring] || !k->has_newest[ring] ||
              another_period(ring, &k->newest[ring], &record))) {
            continue;
        }
        /* The new series' budget covers its three records; every other try is the ring's. */
        if (!kept.new_series && !hist_budget_take(&k->budget[ring], now_s)) {
            kept.no_room = true;
            continue;
        }
        hist_record_t out = record;
        out.new_series = k->owed[ring];
        if (ring == HIST_DAYS) {
            day_figures(k, &out);
        }
        if (!hist_ring_append(&k->ring[ring], &out)) {
            kept.failed = true;
            continue;
        }
        k->newest[ring] = out;
        k->has_newest[ring] = true;
        k->owed[ring] = false;
        k->last = *reading;
        k->has_last = true;
        kept.written |= (uint8_t)(1u << ring);
        if (ends_behind) {
            k->behind = false;
        }
    }
    return kept;
}
