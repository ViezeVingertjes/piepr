#pragma once

/*
 * The nearby networks the setup page offers: the strongest usable ones, by
 * their signal averaged over a few scans. Plain C, no ESP-IDF dependencies,
 * unit-tested.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "wifi_credentials.h"

/* Networks offered on the setup page: the strongest few that are usable. A
 * weaker or hidden network can still be typed in by name. */
#define SETUP_NETWORKS_MAX      10
#define SETUP_NETWORKS_MIN_RSSI (-80) /* dBm; weaker links don't stay connected reliably */

typedef struct {
    char ssid[WIFI_SSID_MAX_LEN + 1];
    int8_t rssi; /* dBm */
    bool secure;
} setup_network_t;

/* True for a name the page can show and post back unchanged: 1 to
 * WIFI_SSID_MAX_LEN bytes of valid UTF-8. */
bool setup_networks_usable(const char *ssid, size_t ssid_len);

/* Adds one scan result to `list` (`*count` entries, at most SETUP_NETWORKS_MAX),
 * kept sorted strongest first. Networks weaker than SETUP_NETWORKS_MIN_RSSI, and
 * hidden (empty), over-long and non-UTF-8 SSIDs (which the page can't show or
 * post back unchanged) are ignored;
 * a name already listed keeps only its strongest entry; on a full list the
 * weakest entry makes way, or the new one is dropped if it is the weakest. */
void setup_networks_add(setup_network_t *list, size_t *count, const char *ssid, size_t ssid_len,
                        int8_t rssi, bool secure);
