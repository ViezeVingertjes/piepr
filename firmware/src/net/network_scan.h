#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_wifi_types.h"
#include "setup_networks.h"

/* Looking around for WiFi networks, in the setup boot. Each call blocks while it
 * scans. */

typedef void (*network_scan_fn)(const wifi_ap_record_t *ap, void *ctx);

/* One scan (about 2 s; the driver refuses while it is busy, so with retries);
 * `fn` gets every access point found, hidden ones too. */
esp_err_t network_scan_each(network_scan_fn fn, void *ctx);

/* Scans a few times (about 8 s) and fills `nets` with the strongest usable
 * networks by average signal (see setup_survey_result). Returns false, leaving
 * `nets` unchanged, if no scan succeeded. */
bool network_scan_survey(setup_network_t *nets, size_t *count);

/* The quietest channel, from one scan; the default one if the scan fails. */
uint8_t network_scan_quietest_channel(void);
