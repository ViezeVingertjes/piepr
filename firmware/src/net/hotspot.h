#pragma once

#include <stdint.h>

#include "esp_netif.h"

/* The setup hotspot. Scans once for the quietest channel, stored in `channel`,
 * then starts WiFi as the WPA2 hotspot SETUP_AP_SSID on it, with an idle station
 * beside it for the page's scans. */
esp_netif_t *hotspot_start(uint8_t *channel);
