#pragma once

#include "json_writer.h"
#include "p1_parse.h"

/* A time as the status and the history write it: the meter's clock, which is
 * local time in the Netherlands, Belgium and Luxembourg. */
static inline void json_put_time(json_writer_t *w, const p1_time_t *t)
{
    json_writer_put(w, "\"20%02u-%02u-%02uT%02u:%02u:%02u+0%d:00\"", t->year, t->month, t->day,
                    t->hour, t->minute, t->second, t->summer ? 2 : 1);
}
