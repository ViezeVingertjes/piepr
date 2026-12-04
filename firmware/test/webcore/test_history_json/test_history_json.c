#include <stdio.h>
#include <string.h>

#include <unity.h>

#include "history_json.h"
#include "hist_time.h"

void setUp(void) {}
void tearDown(void) {}

#define NUM(v)      { (v), true }
#define FRIDAY_1500 (9834u * 1440 + 900) /* 2026-12-04 15:00 */

static char s_out[HISTORY_JSON_HEAD_MAX];

static const hist_record_t HOUR = {
    .minute = FRIDAY_1500,
    .gas_age = 12,
    .delivered_wh = { NUM(4821990), NUM(3907142) },
    .returned_wh = { NUM(0), NUM(0) },
    .gas_l = NUM(2219310),
};

static void assert_row(const char *expected, const hist_record_t *r, bool first)
{
    size_t len = history_json_row(r, first, s_out, HISTORY_JSON_ROW_MAX);
    TEST_ASSERT_EQUAL_STRING(expected, s_out);
    TEST_ASSERT_EQUAL(strlen(expected), len);
}

void test_the_head_names_the_columns(void)
{
    static const char *const COLUMNS =
        "\"columns\":[\"time\",\"delivered_t1_wh\",\"delivered_t2_wh\",\"returned_t1_wh\","
        "\"returned_t2_wh\",\"gas_l\",\"gas_time\",\"lowest_w\",\"peak_w\",\"new_series\"],"
        "\"rows\":[";
    static const struct {
        history_resolution_t resolution;
        const char *name;
    } ALL[] = { { HISTORY_QUARTER, "quarter" }, { HISTORY_HOUR, "hour" }, { HISTORY_DAY, "day" } };
    for (int i = 0; i < 3; i++) {
        char expected[HISTORY_JSON_HEAD_MAX];
        snprintf(expected, sizeof(expected), "{\"resolution\":\"%s\",%s", ALL[i].name, COLUMNS);
        size_t len = history_json_head(ALL[i].resolution, s_out, sizeof(s_out));
        TEST_ASSERT_EQUAL_STRING(expected, s_out);
        TEST_ASSERT_EQUAL(strlen(expected), len);
    }
}

void test_the_head_of_the_minutes(void)
{
    size_t len = history_json_head(HISTORY_MINUTE, s_out, sizeof(s_out));
    TEST_ASSERT_EQUAL_STRING(
        "{\"resolution\":\"minute\",\"columns\":[\"time\",\"power_delivered_w\","
        "\"power_returned_w\"],\"rows\":[",
        s_out);
    TEST_ASSERT_EQUAL(strlen(s_out), len);
}

void test_a_row_is_the_counters_at_a_time(void)
{
    assert_row("[\"2026-12-04T15:00:00+01:00\",4821990,3907142,0,0,2219310,"
               "\"2026-12-04T14:00:00+01:00\",null,null,false]",
               &HOUR, true);
}

void test_a_comma_before_every_row_but_the_first(void)
{
    assert_row(",[\"2026-12-04T15:00:00+01:00\",4821990,3907142,0,0,2219310,"
               "\"2026-12-04T14:00:00+01:00\",null,null,false]",
               &HOUR, false);
}

void test_a_day_row_has_its_figures(void)
{
    hist_record_t r = HOUR;
    r.minute = FRIDAY_1500 - 900;
    r.lowest_w = (p1_num_t)NUM(68);
    r.peak_w = (p1_num_t)NUM(1840);
    assert_row("[\"2026-12-04T00:00:00+01:00\",4821990,3907142,0,0,2219310,"
               "\"2026-12-03T23:00:00+01:00\",68,1840,false]",
               &r, true);
}

void test_what_isnt_known_is_null(void)
{
    hist_record_t r = { .minute = FRIDAY_1500,
                        .gas_age = 3,
                        .returned_wh = { { 9, false }, NUM(7) } };
    assert_row("[\"2026-12-04T15:00:00+01:00\",null,null,null,7,null,null,null,null,false]", &r,
               true);
}

void test_gas_of_an_unknown_time(void)
{
    hist_record_t r = HOUR;
    r.gas_age = HIST_GAS_AGE_UNKNOWN;
    assert_row("[\"2026-12-04T15:00:00+01:00\",4821990,3907142,0,0,2219310,null,null,null,false]",
               &r, true);
}

void test_summer_time_and_a_new_series(void)
{
    hist_record_t r = HOUR;
    r.minute = 9692u * 1440 + 14 * 60 + 31; /* 2026-07-15 14:31 */
    r.summer = true;
    r.gas_age = 1;
    r.new_series = true;
    assert_row("[\"2026-07-15T14:31:00+02:00\",4821990,3907142,0,0,2219310,"
               "\"2026-07-15T14:25:00+02:00\",null,null,true]",
               &r, true);
}

void test_the_longest_row_fits(void)
{
    const hist_record_t r = {
        .minute = HIST_TIME_END - 1,
        .summer = true,
        .gas_age = 14,
        .delivered_wh = { NUM(UINT32_MAX), NUM(UINT32_MAX) },
        .returned_wh = { NUM(UINT32_MAX), NUM(UINT32_MAX) },
        .gas_l = NUM(UINT32_MAX),
        .lowest_w = NUM(HIST_POWER_MAX),
        .peak_w = NUM(HIST_POWER_MAX),
        .new_series = false,
    };
    assert_row(
        ",[\"2099-12-31T23:59:00+02:00\",4294967295,4294967295,4294967295,4294967295,4294967295,"
        "\"2099-12-31T22:45:00+02:00\",65535,65535,false]",
        &r, false);
    TEST_ASSERT_LESS_THAN(HISTORY_JSON_ROW_MAX - 16, strlen(s_out)); /* and room to spare */
}

void test_a_row_that_doesnt_fit_is_nothing(void)
{
    size_t whole = history_json_row(&HOUR, true, s_out, HISTORY_JSON_ROW_MAX);
    memset(s_out, 'x', sizeof(s_out));
    TEST_ASSERT_EQUAL(0, history_json_row(&HOUR, true, s_out, whole));
    TEST_ASSERT_EQUAL_STRING("", s_out);
    TEST_ASSERT_EQUAL(whole, history_json_row(&HOUR, true, s_out, whole + 1));
}

void test_a_minute_row(void)
{
    hist_minute_t m = { .minute = FRIDAY_1500 + 31, .delivered_w = 412, .returned_w = 0 };
    size_t len = history_json_minute(&m, true, s_out, HISTORY_JSON_ROW_MAX);
    TEST_ASSERT_EQUAL_STRING("[\"2026-12-04T15:31:00+01:00\",412,0]", s_out);
    TEST_ASSERT_EQUAL(strlen(s_out), len);

    m = (hist_minute_t){ .minute = HIST_TIME_END - 1, .summer = true, 65535, 65535 };
    history_json_minute(&m, false, s_out, HISTORY_JSON_ROW_MAX);
    TEST_ASSERT_EQUAL_STRING(",[\"2099-12-31T23:59:00+02:00\",65535,65535]", s_out);
    TEST_ASSERT_EQUAL(0, history_json_minute(&m, false, s_out, 10));
}

void test_the_tail(void)
{
    TEST_ASSERT_EQUAL(2, history_json_tail(s_out, HISTORY_JSON_ROW_MAX));
    TEST_ASSERT_EQUAL_STRING("]}", s_out);
    TEST_ASSERT_EQUAL(0, history_json_tail(s_out, 2));
}

static bool query(const char *text, history_resolution_t *resolution, uint32_t *rows)
{
    *resolution = (history_resolution_t)99;
    *rows = 12345;
    return history_json_query(text, strlen(text), resolution, rows);
}

void test_a_query_names_a_resolution(void)
{
    static const struct {
        const char *text;
        history_resolution_t resolution;
        uint32_t rows;
    } GOOD[] = {
        { "resolution=minute", HISTORY_MINUTE, HISTORY_ROWS_ALL },
        { "resolution=quarter", HISTORY_QUARTER, HISTORY_ROWS_ALL },
        { "resolution=hour", HISTORY_HOUR, HISTORY_ROWS_ALL },
        { "resolution=day", HISTORY_DAY, HISTORY_ROWS_ALL },
        { "resolution=hour&rows=1", HISTORY_HOUR, 1 },
        { "rows=24&resolution=day", HISTORY_DAY, 24 },
        { "resolution=hour&rows=007", HISTORY_HOUR, 7 },
        { "resolution=hour&rows=4294967294", HISTORY_HOUR, 4294967294u },
        { "resolution=hour&rows=4294967295", HISTORY_HOUR, HISTORY_ROWS_ALL },
        { "resolution=hour&rows=99999999999999999999999", HISTORY_HOUR, HISTORY_ROWS_ALL },
        { "t=1733324400&resolution=quarter&x", HISTORY_QUARTER, HISTORY_ROWS_ALL },
        { "&&resolution=day&", HISTORY_DAY, HISTORY_ROWS_ALL },
    };
    for (size_t i = 0; i < sizeof(GOOD) / sizeof(GOOD[0]); i++) {
        history_resolution_t resolution;
        uint32_t rows;
        TEST_ASSERT_TRUE_MESSAGE(query(GOOD[i].text, &resolution, &rows), GOOD[i].text);
        TEST_ASSERT_EQUAL_MESSAGE(GOOD[i].resolution, resolution, GOOD[i].text);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(GOOD[i].rows, rows, GOOD[i].text);
    }
}

/* What an answer sent, piece by piece. */
typedef struct {
    char text[8192];
    size_t len, largest;
    unsigned sends;
    unsigned fails_at; /* the send with this number fails (they count from 1); 0: none */
} sink_t;

static bool sink_send(void *ctx, const char *text, size_t len)
{
    sink_t *sink = ctx;
    sink->sends++;
    if (sink->sends == sink->fails_at) {
        return false;
    }
    TEST_ASSERT_TRUE(sink->len + len < sizeof(sink->text));
    memcpy(&sink->text[sink->len], text, len);
    sink->len += len;
    sink->text[sink->len] = '\0';
    sink->largest = len > sink->largest ? len : sink->largest;
    return true;
}

/* An answer of `rows` hours through a buffer of `size`; what history_json_end() said. */
static bool answer_hours(sink_t *sink, unsigned rows, size_t size)
{
    static char buffer[4096];
    history_json_stream_t stream;
    history_json_begin(&stream, HISTORY_HOUR, buffer, size, sink_send, sink);
    for (unsigned i = 0; i < rows; i++) {
        hist_record_t r = HOUR;
        r.minute += 60 * i;
        history_json_add_row(&stream, &r);
    }
    return history_json_end(&stream);
}

void test_an_answer_in_pieces_is_the_answer_in_one(void)
{
    static sink_t whole, pieces;
    whole = pieces = (sink_t){ 0 };
    TEST_ASSERT_TRUE(answer_hours(&whole, 12, 4096));
    TEST_ASSERT_EQUAL(1, whole.sends);
    TEST_ASSERT_EQUAL_STRING_LEN("{\"resolution\":\"hour\",\"columns\":[\"time\",", whole.text, 39);
    TEST_ASSERT_NOT_NULL(strstr(whole.text, "\"rows\":[[\"2026-12-04T15:00:00+01:00\","));
    TEST_ASSERT_NOT_NULL(strstr(whole.text, "false],[\"2026-12-04T16:00:00+01:00\","));
    TEST_ASSERT_NOT_NULL(strstr(whole.text, ",[\"2026-12-05T02:00:00+01:00\","));
    TEST_ASSERT_EQUAL_STRING("false]]}", &whole.text[whole.len - 8]);

    /* The smallest buffer there may be: every piece is sent before the next might not fit. */
    TEST_ASSERT_TRUE(answer_hours(&pieces, 12, HISTORY_JSON_HEAD_MAX));
    TEST_ASSERT_EQUAL_STRING(whole.text, pieces.text);
    TEST_ASSERT_GREATER_THAN(1, pieces.sends);
    TEST_ASSERT_LESS_OR_EQUAL(HISTORY_JSON_HEAD_MAX, pieces.largest);
}

void test_an_answer_without_rows(void)
{
    static sink_t sink;
    sink = (sink_t){ 0 };
    TEST_ASSERT_TRUE(answer_hours(&sink, 0, 4096));
    TEST_ASSERT_EQUAL_STRING("\"rows\":[]}", &sink.text[sink.len - 10]);
}

void test_an_answer_of_minutes(void)
{
    static sink_t sink;
    static char buffer[HISTORY_JSON_HEAD_MAX];
    sink = (sink_t){ 0 };
    history_json_stream_t stream;
    history_json_begin(&stream, HISTORY_MINUTE, buffer, sizeof(buffer), sink_send, &sink);
    for (unsigned i = 0; i < 3; i++) {
        hist_minute_t m = { .minute = FRIDAY_1500 + i, .delivered_w = (uint16_t)(400 + i) };
        history_json_add_minute(&stream, &m);
    }
    TEST_ASSERT_TRUE(history_json_end(&stream));
    TEST_ASSERT_NOT_NULL(strstr(sink.text, "\"rows\":[[\"2026-12-04T15:00:00+01:00\",400,0],"
                                           "[\"2026-12-04T15:01:00+01:00\",401,0],"
                                           "[\"2026-12-04T15:02:00+01:00\",402,0]]}"));
}

void test_a_send_that_fails_ends_the_answer(void)
{
    static sink_t sink;
    for (unsigned fails_at = 1; fails_at <= 3; fails_at++) {
        sink = (sink_t){ .fails_at = fails_at };
        TEST_ASSERT_FALSE(answer_hours(&sink, 12, HISTORY_JSON_HEAD_MAX));
        TEST_ASSERT_EQUAL(fails_at, sink.sends); /* nothing is sent after it */
    }
}

void test_a_buffer_too_small_for_a_piece_sends_nothing(void)
{
    static sink_t sink;
    sink = (sink_t){ 0 };
    TEST_ASSERT_FALSE(answer_hours(&sink, 2, HISTORY_JSON_ROW_MAX - 1));
    TEST_ASSERT_EQUAL(0, sink.sends);
}

void test_a_query_that_asks_for_something_else(void)
{
    static const char *const BAD[] = {
        "",
        "rows=5",
        "resolution",
        "resolution=",
        "resolution=week",
        "resolution=hours",
        "resolution=Hour",
        "resolution=hou",
        "resolution=%68our",
        "xresolution=hour",
        "resolution=hour&rows=",
        "resolution=hour&rows=0",
        "resolution=hour&rows=000",
        "resolution=hour&rows=-1",
        "resolution=hour&rows=+1",
        "resolution=hour&rows=1.5",
        "resolution=hour&rows=5 ",
        "resolution=hour&rows=ten",
        "resolution=hour&rows",
        "resolution=hour&resolution=week",
    };
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        history_resolution_t resolution;
        uint32_t rows;
        TEST_ASSERT_FALSE_MESSAGE(query(BAD[i], &resolution, &rows), BAD[i]);
    }
}

void test_a_query_is_read_no_further_than_its_length(void)
{
    history_resolution_t resolution;
    uint32_t rows;
    TEST_ASSERT_TRUE(history_json_query("resolution=hour&rows=12junk", 23, &resolution, &rows));
    TEST_ASSERT_EQUAL_UINT32(12, rows);
    TEST_ASSERT_FALSE(history_json_query("resolution=hour", 14, &resolution, &rows));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_head_names_the_columns);
    RUN_TEST(test_the_head_of_the_minutes);
    RUN_TEST(test_a_row_is_the_counters_at_a_time);
    RUN_TEST(test_a_comma_before_every_row_but_the_first);
    RUN_TEST(test_a_day_row_has_its_figures);
    RUN_TEST(test_what_isnt_known_is_null);
    RUN_TEST(test_gas_of_an_unknown_time);
    RUN_TEST(test_summer_time_and_a_new_series);
    RUN_TEST(test_the_longest_row_fits);
    RUN_TEST(test_a_row_that_doesnt_fit_is_nothing);
    RUN_TEST(test_a_minute_row);
    RUN_TEST(test_the_tail);
    RUN_TEST(test_an_answer_in_pieces_is_the_answer_in_one);
    RUN_TEST(test_an_answer_without_rows);
    RUN_TEST(test_an_answer_of_minutes);
    RUN_TEST(test_a_send_that_fails_ends_the_answer);
    RUN_TEST(test_a_buffer_too_small_for_a_piece_sends_nothing);
    RUN_TEST(test_a_query_names_a_resolution);
    RUN_TEST(test_a_query_that_asks_for_something_else);
    RUN_TEST(test_a_query_is_read_no_further_than_its_length);
    return UNITY_END();
}
