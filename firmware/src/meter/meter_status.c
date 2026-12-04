#include "meter/meter_status.h"

#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "meter/history.h"
#include "p1_ident.h"
#include "p1_parse.h"

/* One record behind s_lock, held just long enough to change or copy it. A
 * telegram is parsed outside the lock; only the reader's task does that. */

static SemaphoreHandle_t s_lock;
static p1_status_t s_status;  /* the ages are worked out when asked */
static int64_t s_last_ok_us;  /* the last valid telegram, or start-up */
static int64_t s_rejected_us; /* the last rejected one */
static p1_values_t s_parsed;  /* reader task only */

void meter_status_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    configASSERT(s_lock);
    s_last_ok_us = esp_timer_get_time(); /* "ago" counts from start until one arrives */
}

void meter_status_keep(const uint8_t *telegram, size_t len)
{
    char meter[P1_METER_NAME_MAX + 1];
    p1_ident(telegram, len, meter, sizeof(meter));
    p1_parse(telegram, len, &s_parsed);

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.counts.ok++;
    s_status.seen = true;
    memcpy(s_status.meter, meter, sizeof(s_status.meter));
    s_status.values = s_parsed;
    s_last_ok_us = esp_timer_get_time();
    xSemaphoreGive(s_lock);

    history_keep(&s_parsed, meter);
}

void meter_status_reject(p1_framer_result_t why)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (why == P1_FRAMER_OVERFLOW) {
        s_status.counts.overflows++;
    } else if (why == P1_FRAMER_TRUNCATED) {
        s_status.counts.truncated++;
    } else {
        s_status.counts.crc_errors++;
    }
    s_status.rejected = true;
    s_rejected_us = esp_timer_get_time();
    xSemaphoreGive(s_lock);
}

void meter_status_uart_error(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.counts.uart_errors++;
    xSemaphoreGive(s_lock);
}

static uint32_t ms_since(int64_t then_us, int64_t now_us)
{
    int64_t ms = (now_us - then_us) / 1000;
    return ms > UINT32_MAX ? UINT32_MAX : (uint32_t)ms;
}

void meter_status_get(p1_status_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_status;
    int64_t last_ok_us = s_last_ok_us, rejected_us = s_rejected_us;
    xSemaphoreGive(s_lock);

    int64_t now_us = esp_timer_get_time();
    out->age_ms = ms_since(last_ok_us, now_us);
    out->rejected_age_ms = ms_since(rejected_us, now_us);
}
