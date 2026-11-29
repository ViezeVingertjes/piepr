#pragma once

/*
 * What the setup page asks the device for, as JSON: why setup started, and the
 * nearby networks. Plain C, no ESP-IDF dependencies, unit-tested.
 */

#include <stdbool.h>
#include <stddef.h>

#include "json_escape.h"
#include "setup_networks.h"
#include "setup_reason.h"

#define SETUP_JSON_FIXED                                                                           \
    "{\"reason\":\"no_connect\",\"reason_ssid\":\"\",\"scanning\":false,\"networks\":[]}"
#define SETUP_JSON_NETWORK "{\"ssid\":\"\",\"rssi\":-128,\"secure\":false},"
#define SETUP_JSON_MAX                                                                             \
    (sizeof(SETUP_JSON_FIXED) + JSON_ESCAPE_MAX(WIFI_SSID_MAX_LEN) +                               \
     SETUP_SCAN_LIST_MAX * (sizeof(SETUP_JSON_NETWORK) + JSON_ESCAPE_MAX(WIFI_SSID_MAX_LEN)))

/* Writes {"reason":"none|no_connect|auth","reason_ssid":"…","scanning":false,"networks":[{"ssid":
 * "…","rssi":-60,"secure":true},…]} to `out`, NUL-terminated. `reason_ssid`
 * may be NULL. Returns the length, or 0 (with `out` = "") when it doesn't fit. */
size_t setup_json(setup_reason_t reason, const char *reason_ssid, const setup_network_t *nets,
                  size_t count, bool scanning, char *out, size_t out_size);
