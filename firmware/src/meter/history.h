#pragma once

#include <stddef.h>
#include <stdint.h>

#include "hist_keeper.h"
#include "hist_minutes.h"
#include "hist_record.h"
#include "hist_ring.h"
#include "p1_parse.h"

/* The usage history: what the meter's counters said a quarter-hour, an hour and a
 * day apart, on flash in the `store` partition, and the mean power of each of the
 * last 60 minutes in RAM. When a record is written is lib/histcore's to say
 * (hist_keeper.h); here are the flash, the lock and the log. The reader's task
 * writes, any task may read. */

/* Before the reader starts. Without a usable `store` nothing is kept on flash:
 * that is logged, and everything else, the minutes included, works. */
void history_start(void);

/* The values of a valid telegram from `meter` (its name, a C string). Most
 * telegrams cost a few comparisons. A record is a write of 32 bytes; about once a
 * day a sector is erased first, which stops every task for some tens of
 * milliseconds. */
void history_keep(const p1_values_t *values, const char *meter);

/* The rows of a ring (HIST_QUARTERS, HIST_HOURS or HIST_DAYS), oldest first, a few
 * at a time: all of them, or the newest `rows` at most. Records written while it
 * is read are simply read too. */
typedef struct {
    int ring;
    hist_cursor_t cursor;
} history_reader_t;

void history_reader_init(history_reader_t *reader, int ring, uint32_t rows);

/* Up to `max` rows; 0 when there are no more. Never waits longer than a write. */
size_t history_read(history_reader_t *reader, hist_record_t *out, size_t max);

/* The finished minutes, oldest first; returns how many. */
size_t history_minutes(hist_minute_t out[HIST_MINUTES]);
