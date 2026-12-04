#pragma once

/*
 * How often a ring may be written, on the device's own clock: room for
 * HIST_BUDGET_ROOM tries, and one more every half period, never more than that
 * saved up. It keeps a meter that misbehaves from wearing the flash. Plain C, no
 * ESP-IDF dependencies, unit-tested.
 */

#include <stdbool.h>
#include <stdint.h>

#define HIST_BUDGET_ROOM 2

typedef struct {
    uint8_t room;
    uint32_t since_s; /* from when the next one is waited for */
    uint32_t half_period_s;
} hist_budget_t;

/* Full at the start. `period_s`: how often a record is normally due; `now_s`: the
 * uptime in seconds (it may wrap). */
void hist_budget_init(hist_budget_t *b, uint32_t period_s, uint32_t now_s);

/* Takes one if there is room. */
bool hist_budget_take(hist_budget_t *b, uint32_t now_s);
