#pragma once

/* A WiFi network to join: its name and password, within the limits WiFi sets
 * for them. */

#define WIFI_SSID_MAX_LEN 32
#define WIFI_PASS_MIN_LEN 8
#define WIFI_PASS_MAX_LEN 63

typedef struct {
    char ssid[WIFI_SSID_MAX_LEN + 1]; /* NUL-terminated, 1..32 bytes */
    char pass[WIFI_PASS_MAX_LEN + 1]; /* NUL-terminated, empty (open network) or 8..63 bytes */
} wifi_credentials_t;
