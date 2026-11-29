#pragma once

#include <stdbool.h>

#include "setup_reason.h"
#include "wifi_credentials.h"

/* A request for WiFi setup, made in normal mode and carried across the restart
 * that leads into the setup boot. It is lost on power-up and RST: those start
 * normally. */

/* Restarts into the setup boot, where the page shows `reason` for the network
 * `ssid` (may be NULL). Any task; only the first request counts. */
void setup_request_restart(setup_reason_t reason, const char *ssid);

/* At boot, once: true when the previous run asked for setup, with its `reason`
 * and `ssid`. Without a request: false, SETUP_REASON_NONE and "". */
bool setup_request_take(setup_reason_t *reason, char ssid[WIFI_SSID_MAX_LEN + 1]);
