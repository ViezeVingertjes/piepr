#pragma once

/*
 * Keeps the usage history: looks at each telegram's reading and writes what is due
 * to three rings on flash, readings a quarter-hour, an hour and a day apart. All of
 * the rules of when a record is written are here, and nothing else writes the
 * rings. Plain C, no ESP-IDF dependencies, no heap; unit-tested and fuzzed.
 *
 * A telegram counts when it fits the one before it (HIST_FIT_*): one telegram with
 * a wrong digit in it changes nothing. A reading that counts is held against the
 * newest reading taken:
 *   - another meter, a clock more than HIST_BEHIND_MINUTES back, an electricity
 *     counter that fell, or one that rose by more than a house can use: a new
 *     series. All rings get the reading, marked; nobody subtracts across a mark.
 *   - a clock that is a little behind: nothing until it has caught up.
 *   - otherwise each ring gets a record when its quarter-hour, hour or day is
 *     another than that of its newest record.
 * Every try to write passes a budget on the device's own clock (hist_budget.h), so
 * that no input can wear the flash.
 */

#include <stdbool.h>
#include <stdint.h>

#include "hist_budget.h"
#include "hist_record.h"
#include "hist_ring.h"

enum { HIST_QUARTERS, HIST_HOURS, HIST_DAYS, HIST_RINGS };

/* What the keeper uses of the flash it is given, from its start: three sectors of
 * quarters, three of hours, two of days. */
#define HIST_SECTORS 8

#define HIST_FIT_MINUTES    5     /* a telegram fits one at most this long before it */
#define HIST_BEHIND_MINUTES 120   /* a clock set back further starts a new series */
#define HIST_WH_PER_MINUTE  1000  /* 60 kW: more than a house's connection carries, */
#define HIST_WH_SLACK       1000  /* and this on top */
#define HIST_GAS_FIT_L      50000 /* gas may be this much higher than a telegram before */

typedef struct {
    hist_ring_t ring[HIST_RINGS];
    hist_budget_t budget[HIST_RINGS]; /* tries to write a ring */
    hist_budget_t series;             /* new series */
    bool has_newest[HIST_RINGS];
    hist_record_t newest[HIST_RINGS]; /* each ring's newest record */
    bool owed[HIST_RINGS];            /* its next record starts a new series */
    bool has_last;
    hist_record_t last; /* the newest reading taken: what the next is held against */
    bool has_prev;
    hist_record_t prev; /* the telegram before this one */
    bool behind;        /* the clock was behind since the last record of the finest ring in use */
} hist_keeper_t;

/* What became of a reading. */
typedef struct {
    bool counts;     /* it fits the telegram before it */
    bool new_series; /* a new series started with it */
    bool no_room;    /* something was due that a budget had no room for: it waits */
    bool failed;     /* a write didn't reach the flash */
    uint8_t written; /* a bit per ring, 1 << HIST_QUARTERS and so on */
} hist_kept_t;

/* Finds where the rings stand; `now_s` is the uptime in seconds. A ring that can't
 * be used takes no part (its status says why); false when none can. */
bool hist_keeper_open(hist_keeper_t *k, const hist_flash_t *flash, uint32_t now_s);

/* The reading of a telegram (hist_record_from_values()), in the order they came. */
hist_kept_t hist_keeper_keep(hist_keeper_t *k, const hist_record_t *reading, uint32_t now_s);
