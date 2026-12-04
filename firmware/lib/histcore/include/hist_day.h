#pragma once

/*
 * The two figures of a day that its day record carries, from the day's
 * quarter-hour records: the highest quarter (peak) and the lowest quarter of the
 * night without return (standby). Plain C, no ESP-IDF dependencies, unit-tested.
 *
 * A quarter counts when the records at its start and end are both on the
 * quarter-hour, a quarter apart, with no new series at its end. Its power is what
 * was delivered in it times four.
 */

#include <stdbool.h>
#include <stdint.h>

#include "hist_record.h"

#define HIST_NIGHT_FIRST_END 15  /* 00:15: the first quarter of the night ends */
#define HIST_NIGHT_LAST_END  300 /* 05:00: the last one does */

typedef struct {
    uint32_t day; /* days since 2000-01-01: a record's minute / 1440 */
    bool has_prev;
    hist_record_t prev;
    p1_num_t lowest_w; /* absent while no quarter gave one */
    p1_num_t peak_w;
} hist_day_t;

void hist_day_init(hist_day_t *d, uint32_t day);

/* The next record, oldest first. Any records may be given: only quarters that start
 * in the day count (the one that ends at the next day's 00:00 is its last). */
void hist_day_add(hist_day_t *d, const hist_record_t *record);
