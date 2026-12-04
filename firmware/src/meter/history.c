#include "meter/history.h"

#include "config.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "hist_keeper.h"

#define STORE_LABEL "store" /* partitions.csv */

static const char *TAG = LOG_TAG_HISTORY;

/* The keeper and the minutes behind s_lock, held for a write or a copy: a write
 * is where the reader's task may keep a browser waiting, never the other way round
 * for longer than a copy. */
static SemaphoreHandle_t s_lock;
static const esp_partition_t *s_store; /* NULL: no flash to keep it in */
static hist_keeper_t s_keeper;
static hist_minutes_t s_minutes;
static bool s_waiting, s_failing; /* reader task only: what the log said last */

static bool store_read(void *ctx, uint32_t offset, void *out, size_t len)
{
    (void)ctx;
    return s_store != NULL && esp_partition_read(s_store, offset, out, len) == ESP_OK;
}

static bool store_write(void *ctx, uint32_t offset, const void *data, size_t len)
{
    (void)ctx;
    return s_store != NULL && esp_partition_write(s_store, offset, data, len) == ESP_OK;
}

static bool store_erase(void *ctx, uint32_t offset)
{
    (void)ctx;
    return s_store != NULL &&
           esp_partition_erase_range(s_store, offset, HIST_SECTOR_SIZE) == ESP_OK;
}

static const hist_flash_t STORE = { store_read, store_write, store_erase, NULL };

static uint32_t uptime_s(void)
{
    return (uint32_t)(esp_timer_get_time() / US_PER_S);
}

void history_start(void)
{
    static const char *const NAMES[HIST_RINGS] = { "quarter-hours", "hours", "days" };

    s_lock = xSemaphoreCreateMutex();
    configASSERT(s_lock);
    const esp_partition_t *store =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, STORE_LABEL);
    if (store != NULL && store->size >= HIST_SECTORS * HIST_SECTOR_SIZE &&
        store->erase_size == HIST_SECTOR_SIZE) {
        s_store = store;
    }
    /* Also without flash: the keeper says which telegrams count, for the minutes. */
    bool on_flash = hist_keeper_open(&s_keeper, &STORE, uptime_s());
    if (s_store == NULL) {
        ESP_LOGW(TAG, "no \"" STORE_LABEL "\" partition: no usage history, only the last hour at "
                      "/api/history");
        return;
    }
    for (int ring = 0; ring < HIST_RINGS; ring++) {
        if (s_keeper.ring[ring].status == HIST_RING_FOREIGN) {
            ESP_LOGW(TAG, "the %s were written by a later firmware: left alone, not shown",
                     NAMES[ring]);
        } else if (s_keeper.ring[ring].status == HIST_RING_IO) {
            ESP_LOGE(TAG, "the %s can't be read from flash: not kept", NAMES[ring]);
        }
    }
    if (on_flash) {
        ESP_LOGI(TAG, "usage history in \"" STORE_LABEL "\"%s", s_keeper.has_last ? "" : ", empty");
    }
}

void history_keep(const p1_values_t *values, const char *meter)
{
    hist_record_t reading;
    if (!hist_record_from_values(values, hist_record_meter(meter, values->equipment), &reading)) {
        return;
    }
    uint32_t now_s = uptime_s();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    hist_kept_t kept = hist_keeper_keep(&s_keeper, &reading, now_s);
    if (kept.counts) {
        hist_minutes_add(&s_minutes, values);
    }
    xSemaphoreGive(s_lock);

    if (kept.new_series) {
        ESP_LOGW(TAG, "a new series of readings starts: the first, another meter, or a clock "
                      "or counter that went back");
    }
    /* Each said once, until it is over. A flash that fails is tried again, and soon
     * finds no room: that is no news of its own. */
    if (kept.failed) {
        if (!s_failing) {
            ESP_LOGE(TAG, "a record didn't reach the flash; trying again with the next");
        }
        s_failing = true;
    } else if (kept.written != 0) {
        s_failing = false;
    }
    if (kept.counts && !s_failing) {
        if (kept.no_room && !s_waiting) {
            ESP_LOGW(TAG, "more records than the flash is given in this time: they wait");
        }
        s_waiting = kept.no_room;
    }
}

void history_reader_init(history_reader_t *reader, int ring, uint32_t rows)
{
    reader->ring = ring;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    reader->cursor = hist_ring_cursor(&s_keeper.ring[ring], rows);
    xSemaphoreGive(s_lock);
}

size_t history_read(history_reader_t *reader, hist_record_t *out, size_t max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t n = hist_ring_read(&s_keeper.ring[reader->ring], &reader->cursor, out, max);
    xSemaphoreGive(s_lock);
    return n;
}

size_t history_minutes(hist_minute_t out[HIST_MINUTES])
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t n = hist_minutes_get(&s_minutes, out);
    xSemaphoreGive(s_lock);
    return n;
}
