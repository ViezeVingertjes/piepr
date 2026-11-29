#pragma once

/*
 * A few scans taken together: each network's signal averaged, so one weak
 * moment doesn't decide what the setup page lists. Plain C, no ESP-IDF
 * dependencies, unit-tested.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "setup_networks.h"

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
