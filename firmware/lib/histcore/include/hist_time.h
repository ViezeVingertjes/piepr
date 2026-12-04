#pragma once

/*
 * The meter's clock as one number: minutes since 2000-01-01 00:00, local time as
 * the meter writes it. Plain C, no ESP-IDF dependencies, unit-tested.
 */

#include <stdbool.h>
#include <stdint.h>

#include "p1_parse.h"

/* One past the last minute of 2099: every time a meter can write is below it. */
#define HIST_TIME_END    52596000u
#define HIST_DAY_MIN     1440u /* the minutes of a day */
#define HIST_QUARTER_MIN 15u   /* and of a quarter-hour */

/* `t` without its seconds. */
uint32_t hist_time_minutes(const p1_time_t *t);

/* The date and time of `minutes` (below HIST_TIME_END): second 0, present; summer
 * time is not this function's to know and is left false. */
void hist_time_civil(uint32_t minutes, p1_time_t *out);

/* One place in time for a local time: summer time is two hours ahead of it,
 * winter time one. The two 02:30s of an October night are an hour apart. */
int64_t hist_time_instant(uint32_t minutes, bool summer);
