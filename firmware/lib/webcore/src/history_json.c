#include "history_json.h"

#include <string.h>

#include "hist_time.h"
#include "json_time.h"
#include "json_writer.h"

static const char *const RESOLUTIONS[] = {
    [HISTORY_MINUTE] = "minute",
    [HISTORY_QUARTER] = "quarter",
    [HISTORY_HOUR] = "hour",
    [HISTORY_DAY] = "day",
};
#define RESOLUTION_COUNT (sizeof(RESOLUTIONS) / sizeof(RESOLUTIONS[0]))

static bool text_is(const char *s, size_t len, const char *text)
{
    return strlen(text) == len && memcmp(s, text, len) == 0;
}

/* A whole number from 1 up; one that is too large for the type is all there is. */
static bool parse_rows(const char *s, size_t len, uint32_t *rows)
{
    uint64_t value = 0;
    for (size_t i = 0; i < len; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        value = value * 10 + (uint64_t)(s[i] - '0');
        if (value > HISTORY_ROWS_ALL) {
            value = HISTORY_ROWS_ALL;
        }
    }
    *rows = (uint32_t)value;
    return len > 0 && value > 0;
}

static bool parse_resolution(const char *s, size_t len, history_resolution_t *resolution)
{
    for (size_t i = 0; i < RESOLUTION_COUNT; i++) {
        if (text_is(s, len, RESOLUTIONS[i])) {
            *resolution = (history_resolution_t)i;
            return true;
        }
    }
    return false;
}

bool history_json_query(const char *query, size_t len, history_resolution_t *resolution,
                        uint32_t *rows)
{
    bool has_resolution = false;
    *rows = HISTORY_ROWS_ALL;
    for (size_t at = 0; at < len;) {
        size_t end = at, equals;
        while (end < len && query[end] != '&') {
            end++;
        }
        for (equals = at; equals < end && query[equals] != '='; equals++) {
        }
        const char *value = &query[equals < end ? equals + 1 : end];
        size_t value_len = (size_t)(&query[end] - value);
        if (text_is(&query[at], equals - at, "resolution")) {
            if (!parse_resolution(value, value_len, resolution)) {
                return false;
            }
            has_resolution = true;
        } else if (text_is(&query[at], equals - at, "rows") &&
                   !parse_rows(value, value_len, rows)) {
            return false;
        }
        at = end + 1;
    }
    return has_resolution;
}

static void put_time(json_writer_t *w, uint32_t minute, bool summer)
{
    p1_time_t t;
    hist_time_civil(minute, &t);
    t.summer = summer;
    json_put_time(w, &t);
}

static void put_num(json_writer_t *w, p1_num_t n)
{
    if (n.present) {
        json_writer_put(w, ",%lu", (unsigned long)n.value);
    } else {
        json_writer_put(w, ",null");
    }
}

size_t history_json_head(history_resolution_t resolution, char *out, size_t out_size)
{
    json_writer_t w;
    json_writer_init(&w, out, out_size);
    json_writer_put(&w, "{\"resolution\":\"%s\",\"columns\":[\"time\",%s],\"rows\":[",
                    RESOLUTIONS[resolution],
                    resolution == HISTORY_MINUTE
                        ? "\"power_delivered_w\",\"power_returned_w\""
                        : "\"delivered_t1_wh\",\"delivered_t2_wh\",\"returned_t1_wh\","
                          "\"returned_t2_wh\",\"gas_l\",\"gas_time\",\"lowest_w\",\"peak_w\","
                          "\"new_series\"");
    return json_writer_finish(&w);
}

size_t history_json_row(const hist_record_t *record, bool first, char *out, size_t out_size)
{
    json_writer_t w;
    uint32_t gas_minute;
    json_writer_init(&w, out, out_size);
    json_writer_put(&w, first ? "[" : ",[");
    put_time(&w, record->minute, record->summer);
    put_num(&w, record->delivered_wh[0]);
    put_num(&w, record->delivered_wh[1]);
    put_num(&w, record->returned_wh[0]);
    put_num(&w, record->returned_wh[1]);
    put_num(&w, record->gas_l);
    if (hist_record_gas_minute(record, &gas_minute)) {
        json_writer_put(&w, ",");
        put_time(&w, gas_minute, record->summer);
    } else {
        json_writer_put(&w, ",null");
    }
    put_num(&w, record->lowest_w);
    put_num(&w, record->peak_w);
    json_writer_put(&w, record->new_series ? ",true]" : ",false]");
    return json_writer_finish(&w);
}

size_t history_json_minute(const hist_minute_t *minute, bool first, char *out, size_t out_size)
{
    json_writer_t w;
    json_writer_init(&w, out, out_size);
    json_writer_put(&w, first ? "[" : ",[");
    put_time(&w, minute->minute, minute->summer);
    json_writer_put(&w, ",%u,%u]", minute->delivered_w, minute->returned_w);
    return json_writer_finish(&w);
}

size_t history_json_tail(char *out, size_t out_size)
{
    json_writer_t w;
    json_writer_init(&w, out, out_size);
    json_writer_put(&w, "]}");
    return json_writer_finish(&w);
}

/* Sends what is gathered when one more piece might not fit after it. */
static void make_room(history_json_stream_t *s)
{
    if (s->failed || s->len + HISTORY_JSON_ROW_MAX <= s->size) {
        return;
    }
    s->failed = !s->send(s->ctx, s->buffer, s->len);
    s->len = 0;
}

void history_json_begin(history_json_stream_t *s, history_resolution_t resolution, char *buffer,
                        size_t size, history_json_send_t send, void *ctx)
{
    *s = (history_json_stream_t){
        .buffer = buffer, .size = size, .send = send, .ctx = ctx, .first = true
    };
    s->len = history_json_head(resolution, buffer, size);
    s->failed = s->len == 0 || size < HISTORY_JSON_ROW_MAX;
}

void history_json_add_row(history_json_stream_t *s, const hist_record_t *record)
{
    make_room(s);
    if (!s->failed) {
        s->len += history_json_row(record, s->first, &s->buffer[s->len], s->size - s->len);
        s->first = false;
    }
}

void history_json_add_minute(history_json_stream_t *s, const hist_minute_t *minute)
{
    make_room(s);
    if (!s->failed) {
        s->len += history_json_minute(minute, s->first, &s->buffer[s->len], s->size - s->len);
        s->first = false;
    }
}

bool history_json_end(history_json_stream_t *s)
{
    make_room(s);
    if (!s->failed) {
        s->len += history_json_tail(&s->buffer[s->len], s->size - s->len);
        s->failed = !s->send(s->ctx, s->buffer, s->len);
    }
    return !s->failed;
}
