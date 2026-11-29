#pragma once

#include <stdbool.h>

#include "esp_netif_ip_addr.h"
#include "wifi_credentials.h"

/* The connection to the saved network, in normal mode: WiFi as a station. (Not
 * "wifi_station": the WiFi driver has functions of its own by that name.) */

/* Starts the station with hostname HOSTNAME; it reconnects by itself, with a
 * 1 -> 30 s back-off. creds == NULL starts it without connecting (no network
 * known). nvs_available: see wifi_driver_init(). */
void station_start(bool nvs_available, const wifi_credentials_t *creds);

/* True while associated and holding an IP address. */
bool station_connected(void);

/* True once the station got an IP address since boot. */
bool station_ever_connected(void);

/* Consecutive disconnects with an authentication-type reason (wrong password or
 * a link too weak for the handshake); reset by any other outcome. */
unsigned station_auth_failures(void);

/* The device's own address on the network; false when not connected. */
bool station_ip(esp_ip4_addr_t *ip);

/* Signal of the current access point in dBm; false when not connected. */
bool station_rssi(int *rssi);
