#include "net/hotspot.h"

#include <string.h>

#include "config.h"
#include "esp_wifi.h"
#include "gen/secrets_gen.h"
#include "net/network_scan.h"
#include "net/wifi_driver.h"
#include "wifi_credentials.h"

_Static_assert(sizeof(SETUP_PASS) - 1 >= WIFI_PASS_MIN_LEN &&
                   sizeof(SETUP_PASS) - 1 <= WIFI_PASS_MAX_LEN,
               "setup_pass in secrets.ini must be 8-63 bytes");

esp_netif_t *hotspot_start(uint8_t *channel)
{
    wifi_driver_init(true);
    esp_netif_t *netif = esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    *channel = network_scan_quietest_channel();
    ESP_ERROR_CHECK(esp_wifi_stop());

    wifi_config_t ap_config = {
        .ap = {
            .ssid_len = sizeof(SETUP_AP_SSID) - 1,
            .channel = *channel,
            .max_connection = SETUP_AP_MAX_STATIONS,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    memcpy(ap_config.ap.ssid, SETUP_AP_SSID, sizeof(SETUP_AP_SSID) - 1);
    memcpy(ap_config.ap.password, SETUP_PASS, sizeof(SETUP_PASS) - 1);

    /* The hotspot is fully configured before it starts, in ESP-IDF's example
     * order (mode, bandwidth, config with explicit channel): changing these on a
     * running hotspot left it invisible or unjoinable. The idle station serves the
     * page's scans. 20 MHz: the default 40 MHz in a crowded 2.4 GHz band was not
     * joinable for an Android phone. */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    wifi_bandwidths_t bandwidth = { .ghz_2g = WIFI_BW20 };
    ESP_ERROR_CHECK(esp_wifi_set_bandwidths(WIFI_IF_AP, &bandwidth));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    return netif;
}
