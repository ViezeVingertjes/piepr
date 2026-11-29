#include "meter/p1_reader.h"

#include <stdbool.h>

#include "config.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "meter/meter_status.h"
#include "p1_framer.h"
#include "p1_ident.h"
#include "sdkconfig.h"

/* Results are counted (meter_status.h) and logged once per STATS_PERIOD_S, never
 * per event: an unplugged cable gives a continuous break condition, a noisy line
 * many bad frames.
 *
 * Each valid telegram goes to the sinks first, the programs that are waiting
 * for it, and is only then parsed for the status page. */

#define P1_UART_NUM            UART_NUM_1
#define UART_RX_BUF_SIZE       2048 /* drained continuously; ~180 ms of slack */
#define UART_EVENT_QUEUE_LEN   20
#define UART_RX_FULL_THRESHOLD 64 /* of 128 FIFO bytes (default 120): ~5 ms headroom */
#define READ_CHUNK_SIZE        256
#define EVENT_TIMEOUT_MS       1000
_Static_assert(EVENT_TIMEOUT_MS < CONFIG_ESP_TASK_WDT_TIMEOUT_S * 1000, "must feed the watchdog");
#define STATS_PERIOD_S 60

static const char *TAG = LOG_TAG_P1;

static QueueHandle_t s_uart_queue;
static p1_framer_t s_framer; /* 4 KB: static, not on the task stack */
static const p1_reader_sink_t *s_sinks;
static size_t s_sink_count;
static p1_counts_t s_logged; /* the counts at the last log line: it shows the difference */
static bool s_receiving;     /* cleared when a minute passes without a valid telegram */

static void deliver(const uint8_t *telegram, size_t len)
{
    for (size_t i = 0; i < s_sink_count; i++) {
        s_sinks[i](telegram, len);
    }
    meter_status_keep(telegram, len);
    if (!s_receiving) {
        s_receiving = true;
        char meter[P1_METER_NAME_MAX + 1];
        p1_ident(telegram, len, meter, sizeof(meter));
        ESP_LOGI(TAG, "telegrams arriving from \"%s\" (%u bytes each)", meter, (unsigned)len);
    }
}

static void feed_bytes(const uint8_t *data, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        p1_framer_result_t result = p1_framer_push(&s_framer, data[i]);
        if (result == P1_FRAMER_OK) {
            size_t len;
            const uint8_t *telegram = p1_framer_telegram(&s_framer, &len);
            deliver(telegram, len);
        } else if (result != P1_FRAMER_NONE) {
            meter_status_reject(result);
        }
    }
}

static void handle_event(const uart_event_t *ev)
{
    static uint8_t chunk[READ_CHUNK_SIZE];

    switch (ev->type) {
    case UART_DATA: {
        /* Drain everything buffered, not just ev->size: if an event was ever
         * lost (queue full), its bytes would otherwise lag behind forever. */
        int n;
        while ((n = uart_read_bytes(P1_UART_NUM, chunk, sizeof(chunk), 0)) > 0) {
            feed_bytes(chunk, (size_t)n);
        }
        break;
    }
    case UART_FIFO_OVF:
    case UART_BUFFER_FULL:
        xQueueReset(s_uart_queue); /* before the flush: no event may outlive it */
        uart_flush_input(P1_UART_NUM);
        /* fall through */
    case UART_BREAK:
        p1_framer_init(&s_framer);
        meter_status_uart_error();
        break;
    default:
        break;
    }
}

/* One line per minute with the counts; a silent minute is a warning, and the
 * next valid telegram is announced again. */
static void log_stats(void)
{
    static p1_status_t status; /* not on the task's stack */
    meter_status_get(&status);
    const p1_counts_t *counts = &status.counts;
    unsigned idle_s = (unsigned)(status.age_ms / 1000);
    bool stale = idle_s >= STATS_PERIOD_S;
    ESP_LOG_LEVEL(stale ? ESP_LOG_WARN : ESP_LOG_INFO, TAG,
                  "last %ds: ok %lu, crc %lu, overflow %lu, cut off %lu, uart errors %lu; last "
                  "valid telegram %us "
                  "ago%s",
                  STATS_PERIOD_S, (unsigned long)(counts->ok - s_logged.ok),
                  (unsigned long)(counts->crc_errors - s_logged.crc_errors),
                  (unsigned long)(counts->overflows - s_logged.overflows),
                  (unsigned long)(counts->truncated - s_logged.truncated),
                  (unsigned long)(counts->uart_errors - s_logged.uart_errors), idle_s,
                  stale ? " (check wiring / pull-up / pin 2)" : "");
    if (stale) {
        s_receiving = false;
    }
    s_logged = *counts;
}

static void reader_task(void *arg)
{
    (void)arg;
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));

    int64_t next_stats_us = esp_timer_get_time() + STATS_PERIOD_S * US_PER_S;

    for (;;) {
        esp_task_wdt_reset();

        uart_event_t ev;
        if (xQueueReceive(s_uart_queue, &ev, pdMS_TO_TICKS(EVENT_TIMEOUT_MS)) == pdTRUE) {
            handle_event(&ev);
        }

        int64_t now = esp_timer_get_time();
        if (now >= next_stats_us) {
            next_stats_us = now + STATS_PERIOD_S * US_PER_S;
            log_stats();
        }
    }
}

void p1_reader_start(const p1_reader_sink_t *sinks, size_t count)
{
    s_sinks = sinks;
    s_sink_count = count;
    p1_framer_init(&s_framer);
    meter_status_init();

    const uart_config_t cfg = {
        .baud_rate = P1_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(P1_UART_NUM, UART_RX_BUF_SIZE, 0, UART_EVENT_QUEUE_LEN,
                                        &s_uart_queue, ESP_INTR_FLAG_IRAM));
    ESP_ERROR_CHECK(uart_param_config(P1_UART_NUM, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(P1_UART_NUM, UART_PIN_NO_CHANGE, BOARD_P1_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_set_line_inverse(P1_UART_NUM, UART_SIGNAL_RXD_INV));
    /* Headroom when interrupts are briefly delayed. */
    ESP_ERROR_CHECK(uart_set_rx_full_threshold(P1_UART_NUM, UART_RX_FULL_THRESHOLD));
    gpio_pullup_en(BOARD_P1_RX_GPIO); /* in parallel with the external 2.2k */

    BaseType_t ok = xTaskCreate(reader_task, "p1_reader", P1_READER_TASK_STACK, NULL,
                                P1_READER_TASK_PRIO, NULL);
    configASSERT(ok == pdPASS);
    ESP_LOGI(TAG, "reading P1 on GPIO%d, %d baud, inverted", BOARD_P1_RX_GPIO, P1_BAUD);
}
