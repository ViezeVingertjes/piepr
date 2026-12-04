#pragma once

/*
 * The usage history as JSON, written a piece at a time so that it never has to fit
 * a buffer as a whole: a head, a row per record or minute, a tail; and an answer
 * made of those, sent on whenever the buffer is full. Plain C, no
 * ESP-IDF dependencies, no heap; unit-tested and fuzzed.
 *
 * {"resolution":"hour",
 *  "columns":["time","delivered_t1_wh","delivered_t2_wh","returned_t1_wh","returned_t2_wh",
 *             "gas_l","gas_time","lowest_w","peak_w","new_series"],
 *  "rows":[["2026-12-04T15:00:00+01:00",4821990,3907142,0,0,2219310,
 *           "2026-12-04T14:00:00+01:00",null,null,false], …]}
 *
 * {"resolution":"minute","columns":["time","power_delivered_w","power_returned_w"],
 *  "rows":[["2026-12-04T15:31:00+01:00",412,0], …]}
 *
 * Names, units and times are those of status_json; what isn't known is null.
 * "gas_time" is written with the offset of "time".
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hist_minutes.h"
#include "hist_record.h"

typedef enum { HISTORY_MINUTE, HISTORY_QUARTER, HISTORY_HOUR, HISTORY_DAY } history_resolution_t;

#define HISTORY_ROWS_ALL      UINT32_MAX
#define HISTORY_JSON_HEAD_MAX 224 /* fits any head */
#define HISTORY_JSON_ROW_MAX  160 /* fits any row, and the tail */

/* What a request asks for, from the query of its URL (`len` characters, without the
 * question mark): "resolution=minute|quarter|hour|day", and "rows=N" for the newest
 * N at most (HISTORY_ROWS_ALL without it). Other keys are not looked at. False for
 * anything else: no resolution or one that doesn't exist, a `rows` that isn't a
 * whole number from 1 up. */
bool history_json_query(const char *query, size_t len, history_resolution_t *resolution,
                        uint32_t *rows);

/* Each writes its piece to `out`, NUL-terminated, and returns its length; 0 (with
 * `out` = "") when it doesn't fit `out_size`. `first`: no row came before it. */
size_t history_json_head(history_resolution_t resolution, char *out, size_t out_size);
size_t history_json_row(const hist_record_t *record, bool first, char *out, size_t out_size);
size_t history_json_minute(const hist_minute_t *minute, bool first, char *out, size_t out_size);
size_t history_json_tail(char *out, size_t out_size);

/* An answer on its way out: the pieces are gathered in `buffer` and handed to
 * `send` before the next might not fit, and at the end. A send that fails (it
 * returns false) ends it: nothing more is sent, and `failed` says so. */
typedef bool (*history_json_send_t)(void *ctx, const char *text, size_t len);

typedef struct {
    char *buffer;
    size_t size, len;
    history_json_send_t send;
    void *ctx;
    bool first;  /* no row yet */
    bool failed; /* read it to stop gathering rows that won't be sent */
} history_json_stream_t;

/* `size`: HISTORY_JSON_HEAD_MAX at least; in less than fits a piece, nothing is sent. */
void history_json_begin(history_json_stream_t *s, history_resolution_t resolution, char *buffer,
                        size_t size, history_json_send_t send, void *ctx);
void history_json_add_row(history_json_stream_t *s, const hist_record_t *record);
void history_json_add_minute(history_json_stream_t *s, const hist_minute_t *minute);
/* True when all of it was sent; false leaves the answer cut off. */
bool history_json_end(history_json_stream_t *s);
