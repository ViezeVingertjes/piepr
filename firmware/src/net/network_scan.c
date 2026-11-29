#include "net/network_scan.h"

#include <stdlib.h>
#include <string.h>

#include "channel_pick.h"
#include "config.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "setup_survey.h"

#define SCAN_ATTEMPTS 5
#define SCAN_RETRY_MS 1000 /* the driver refuses a scan while it is busy */
#define SURVEY_ROUNDS 3    /* averaged: one weak moment doesn't decide the order */
#define SURVEY_MAX    48   /* network names tracked while surveying */
#define CHANNEL_APS   32   /* access points used to pick the hotspot channel */

static const char *TAG = LOG_TAG_NET;

esp_err_t network_scan_each(network_scan_fn fn, void *ctx)
{
    const wifi_scan_config_t scan = { .show_hidden = true };
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < SCAN_ATTEMPTS && err != ESP_OK; attempt++) {
        if (attempt > 0) {
            vTaskDelay(pdMS_TO_TICKS(SCAN_RETRY_MS));
        }
        err = esp_wifi_scan_start(&scan, true);
    }
    if (err != ESP_OK) {
        return err;
    }
    wifi_ap_record_t ap;
    while (esp_wifi_scan_get_ap_record(&ap) == ESP_OK) {
        fn(&ap, ctx);
    }
    esp_wifi_clear_ap_list();
    return ESP_OK;
}

typedef struct {
    setup_survey_entry_t *entries;
    size_t count;
    uint8_t round;
} survey_t;

static void survey_add(const wifi_ap_record_t *ap, void *ctx)
{
    survey_t *survey = ctx;
    const char *ssid = (const char *)ap->ssid;
    setup_survey_add(survey->entries, &survey->count, SURVEY_MAX, survey->round, ssid,
                     strnlen(ssid, sizeof(ap->ssid)), ap->rssi, ap->authmode != WIFI_AUTH_OPEN);
}

bool network_scan_survey(setup_network_t *nets, size_t *count)
{
    survey_t survey = { .entries = malloc(SURVEY_MAX * sizeof(setup_survey_entry_t)) };
    if (survey.entries == NULL) {
        ESP_LOGE(TAG, "no memory for the network survey");
        return false;
    }
    unsigned scans = 0;
    for (survey.round = 0; survey.round < SURVEY_ROUNDS; survey.round++) {
        scans += network_scan_each(survey_add, &survey) == ESP_OK;
    }
    if (scans > 0) {
        *count = 0;
        setup_survey_result(survey.entries, survey.count, nets, count);
        ESP_LOGI(TAG, "%u networks nearby, %u listed", (unsigned)survey.count, (unsigned)*count);
    } else {
        ESP_LOGE(TAG, "network scan failed");
    }
    free(survey.entries);
    return scans > 0;
}

typedef struct {
    channel_pick_ap_t aps[CHANNEL_APS];
    size_t count;
} heard_t;

static void heard_add(const wifi_ap_record_t *ap, void *ctx)
{
    heard_t *heard = ctx;
    if (heard->count < CHANNEL_APS) {
        heard->aps[heard->count++] =
            (channel_pick_ap_t){ .channel = ap->primary, .rssi = ap->rssi };
    }
}

uint8_t network_scan_quietest_channel(void)
{
    heard_t heard = { .count = 0 };
    network_scan_each(heard_add, &heard); /* nothing heard, or no scan: the default channel */
    return channel_pick_quietest(heard.aps, heard.count);
}
