#include "setup_networks.h"

#include <string.h>

#include "utf8.h"

bool setup_networks_usable(const char *ssid, size_t len)
{
    return len > 0 && len <= WIFI_SSID_MAX_LEN && utf8_valid(ssid, len);
}

void setup_networks_add(setup_network_t *list, size_t *count, const char *ssid, size_t ssid_len,
                        int8_t rssi, bool secure)
{
    if (rssi < SETUP_NETWORKS_MIN_RSSI || !setup_networks_usable(ssid, ssid_len)) {
        return;
    }
    setup_network_t entry = { .rssi = rssi, .secure = secure };
    memcpy(entry.ssid, ssid, ssid_len);

    for (size_t i = 0; i < *count; i++) {
        if (strcmp(list[i].ssid, entry.ssid) == 0) {
            if (list[i].rssi >= rssi) {
                return;
            }
            memmove(&list[i], &list[i + 1], (*count - i - 1) * sizeof(list[0]));
            (*count)--;
            break;
        }
    }
    if (*count == SETUP_NETWORKS_MAX) {
        if (list[*count - 1].rssi >= rssi) {
            return;
        }
        (*count)--;
    }

    size_t pos = 0;
    while (pos < *count && list[pos].rssi >= rssi) {
        pos++;
    }
    memmove(&list[pos + 1], &list[pos], (*count - pos) * sizeof(list[0]));
    list[pos] = entry;
    (*count)++;
}
