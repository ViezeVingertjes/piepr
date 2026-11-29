#pragma once

#include "esp_netif.h"

/* What makes a phone that joined the setup hotspot open the page by itself: the
 * hotspot's DHCP names this device as DNS server and `url` as the portal (RFC
 * 8910), and a DNS task answers every name with the hotspot's own address `ip`.
 * `url` must stay valid. */
void captive_start(esp_netif_t *ap, const esp_netif_ip_info_t *ip, const char *url);
