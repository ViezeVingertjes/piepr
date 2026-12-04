#pragma once

/*
 * The mean power of each of the last HIST_MINUTES minutes on the meter's clock, in
 * RAM. Plain C, no ESP-IDF dependencies, no heap, unit-tested.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "p1_parse.h"

#define HIST_MINUTES 60

typedef struct {
    uint32_t minute; /* its start, as hist_time_minutes() */
    bool summer;
    uint16_t delivered_w; /* the mean over its telegrams; stops at 65,535 */
    uint16_t returned_w;
} hist_minute_t;

/* All zeros is an empty one. */
typedef struct {
    hist_minute_t done[HIST_MINUTES]; /* the finished minutes, a ring */
    uint8_t next;                     /* where the next finished minute goes */
    uint8_t count;
    bool running; /* a minute is being added up: */
    uint32_t minute;
    bool summer;
    uint32_t telegrams;
    uint64_t delivered_sum, returned_sum;
} hist_minutes_t;

/* A telegram's power; a value the meter doesn't send counts as nothing sent. A
 * telegram without a time is not looked at. A clock that goes back, or more than an
 * hour forward, empties the minutes. */
void hist_minutes_add(hist_minutes_t *m, const p1_values_t *v);

/* The finished minutes, oldest first; a minute without telegrams is not among them.
 * Returns how many. */
size_t hist_minutes_get(const hist_minutes_t *m, hist_minute_t out[HIST_MINUTES]);
