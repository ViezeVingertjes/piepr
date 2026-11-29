#pragma once

/*
 * The nearby networks the setup page offers: the strongest usable ones, by
 * their signal averaged over a few scans. Plain C, no ESP-IDF dependencies,
 * unit-tested.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "wifi_form.h"

/* Networks offered on the setup page: the strongest few that are usable. A
 * weaker or hidden network can still be typed in by name. */
#define SETUP_NETWORKS_MAX      10
#define SETUP_NETWORKS_MIN_RSSI (-80) /* dBm; weaker links don't stay connected reliably */

typedef struct {
    char ssid[WIFI_SSID_MAX_LEN + 1];
    int8_t rssi; /* dBm */
    bool secure;
} setup_network_t;

/* Adds one scan result to `list` (`*count` entries, at most SETUP_NETWORKS_MAX),
 * kept sorted strongest first. Networks weaker than SETUP_NETWORKS_MIN_RSSI, and
 * hidden (empty), over-long and non-UTF-8 SSIDs (which the page can't show or
 * post back unchanged) are ignored;
 * a name already listed keeps only its strongest entry; on a full list the
 * weakest entry makes way, or the new one is dropped if it is the weakest. */
void setup_networks_add(setup_network_t *list, size_t *count, const char *ssid, size_t ssid_len,
                        int8_t rssi, bool secure);

/* One network in a survey: its signal summed over several scans, so a momentary
 * dip doesn't decide the order. */
typedef struct {
    char ssid[WIFI_SSID_MAX_LEN + 1];
    int16_t rssi_sum; /* of the strongest reading per scan */
    uint8_t scans;    /* scans that saw it */
    uint8_t last_scan;
    int8_t scan_rssi; /* strongest reading in `last_scan` */
    bool secure;
} setup_survey_entry_t;

/* Adds one reading from scan number `scan` (0, 1, ...) to `survey` (`*count`
 * entries, at most `max`). A name seen twice in one scan (several access points)
 * counts once, with its strongest reading; it is secure if any of them is. Invalid
 * names are ignored; when the survey is full, a new name replaces the weakest one
 * if its reading is stronger than that one's average. */
void setup_survey_add(setup_survey_entry_t *survey, size_t *count, size_t max, uint8_t scan,
                      const char *ssid, size_t ssid_len, int8_t rssi, bool secure);

/* Fills `list` like setup_networks_add, using each network's average signal. */
void setup_survey_result(const setup_survey_entry_t *survey, size_t count, setup_network_t *list,
                         size_t *list_count);
