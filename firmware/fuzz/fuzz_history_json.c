/* libFuzzer harness: any query, record and minute into history_json.
 * Run: fuzz/run.sh history_json */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hist_time.h"
#include "history_json.h"

typedef struct {
    const uint8_t *data;
    size_t size;
} input_t;

/* The next `n` bytes of the input, zeros once it runs out. */
static void take(input_t *in, void *out, size_t n)
{
    size_t have = n < in->size ? n : in->size;
    memset(out, 0, n);
    memcpy(out, in->data, have);
    in->data += have;
    in->size -= have;
}

static uint32_t take_u32(input_t *in)
{
    uint32_t v;
    take(in, &v, sizeof(v));
    return v;
}

static uint8_t take_u8(input_t *in)
{
    uint8_t v;
    take(in, &v, 1);
    return v;
}

/* Any record that can be on flash. */
static hist_record_t take_record(input_t *in)
{
    uint32_t f[8];
    uint8_t b[3];
    take(in, f, sizeof(f));
    take(in, b, sizeof(b));
    return (hist_record_t){
        .minute = f[0] % HIST_TIME_END,
        .summer = b[0] & 1,
        .gas_age = b[0] >> 4,
        .delivered_wh = { { f[1], b[1] & 1 }, { f[2], b[1] & 2 } },
        .returned_wh = { { f[3], b[1] & 4 }, { f[4], b[1] & 8 } },
        .gas_l = { f[5], b[1] & 16 },
        .lowest_w = { f[6] % (HIST_POWER_MAX + 1), b[1] & 32 },
        .peak_w = { f[7] % (HIST_POWER_MAX + 1), b[1] & 64 },
        .new_series = b[1] & 128,
        .meter = b[2],
    };
}

/* A piece is whole, ends as it should and is as long as it says. */
static void check(const char *out, size_t len, size_t max, char last)
{
    assert(len > 0 && len < max);
    assert(strlen(out) == len);
    assert(out[len - 1] == last);
}

/* How much an answer sent, and its largest piece. */
typedef struct {
    size_t len, largest;
} sink_t;

static bool sink_send(void *ctx, const char *text, size_t len)
{
    sink_t *sink = ctx;
    assert(strlen(text) >= len);
    sink->len += len;
    sink->largest = len > sink->largest ? len : sink->largest;
    return true;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    /* The input as a query, in a buffer of exactly its size. */
    char *query = malloc(size > 0 ? size : 1);
    assert(query != NULL);
    memcpy(query, data, size);
    history_resolution_t resolution;
    uint32_t rows;
    if (history_json_query(query, size, &resolution, &rows)) {
        assert(resolution <= HISTORY_DAY);
        assert(rows >= 1);
    }
    free(query);

    /* The input as a record and a minute. */
    input_t in = { data, size };
    char out[HISTORY_JSON_HEAD_MAX], small[HISTORY_JSON_ROW_MAX];
    const bool first = take_u8(&in) & 1;
    const size_t room = take_u8(&in) % (HISTORY_JSON_ROW_MAX + 1);
    const hist_record_t record = take_record(&in);
    const hist_minute_t minute = { .minute = take_u32(&in) % HIST_TIME_END,
                                   .summer = take_u8(&in) & 1,
                                   .delivered_w = (uint16_t)take_u32(&in),
                                   .returned_w = (uint16_t)take_u32(&in) };

    size_t len = history_json_row(&record, first, out, HISTORY_JSON_ROW_MAX);
    check(out, len, HISTORY_JSON_ROW_MAX, ']');
    assert(out[0] == (first ? '[' : ','));
    size_t fitted = history_json_row(&record, first, small, room);
    assert(room > len ? fitted == len && memcmp(out, small, len + 1) == 0
                      : fitted == 0 && (room == 0 || small[0] == '\0'));

    len = history_json_minute(&minute, first, out, HISTORY_JSON_ROW_MAX);
    check(out, len, HISTORY_JSON_ROW_MAX, ']');

    for (int r = HISTORY_MINUTE; r <= HISTORY_DAY; r++) {
        len = history_json_head((history_resolution_t)r, out, sizeof(out));
        check(out, len, sizeof(out), '[');
    }
    len = history_json_tail(out, HISTORY_JSON_ROW_MAX);
    check(out, len, HISTORY_JSON_ROW_MAX, '}');

    /* An answer of a few rows through a buffer of any size: all of it, in pieces
     * that fit, or nothing when the buffer is too small for a piece. */
    static char buffer[2 * HISTORY_JSON_HEAD_MAX];
    const size_t buffer_size = take_u32(&in) % (sizeof(buffer) + 1);
    const unsigned count = take_u8(&in) % 8;
    sink_t sink = { 0 };
    history_json_stream_t answer;
    history_json_begin(&answer, HISTORY_HOUR, buffer, buffer_size, sink_send, &sink);
    for (unsigned i = 0; i < count; i++) {
        history_json_add_row(&answer, &record);
    }
    if (history_json_end(&answer)) {
        size_t whole = history_json_head(HISTORY_HOUR, out, sizeof(out)) + len;
        whole += count > 0 ? history_json_row(&record, true, out, HISTORY_JSON_ROW_MAX) : 0;
        whole += count > 1
                     ? (count - 1) * history_json_row(&record, false, out, HISTORY_JSON_ROW_MAX)
                     : 0;
        assert(sink.len == whole && sink.largest <= buffer_size);
    } else {
        assert(sink.len == 0 && buffer_size < HISTORY_JSON_HEAD_MAX);
    }
    return 0;
}
