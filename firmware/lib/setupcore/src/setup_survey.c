#include "setup_survey.h"

#include <string.h>

/* Average signal, rounded down: half a dB short of a limit doesn't pass it. */
static int8_t survey_average(const setup_survey_entry_t *e)
{
    int sum = e->rssi_sum;
    int n = e->scans;
    return (int8_t)(sum >= 0 ? sum / n : -((-sum + n - 1) / n));
}

void setup_survey_add(setup_survey_entry_t *survey, size_t *count, size_t max, uint8_t scan,
                      const char *ssid, size_t ssid_len, int8_t rssi, bool secure)
{
    if (!setup_networks_usable(ssid, ssid_len)) {
        return;
    }
    for (size_t i = 0; i < *count; i++) {
        setup_survey_entry_t *e = &survey[i];
        if (strlen(e->ssid) != ssid_len || memcmp(e->ssid, ssid, ssid_len) != 0) {
            continue;
        }
        e->secure = e->secure || secure; /* then a password is asked for */
        if (e->last_scan != scan) {
            e->last_scan = scan;
            e->scan_rssi = rssi;
            e->rssi_sum += rssi;
            e->scans++;
        } else if (rssi > e->scan_rssi) {
            e->rssi_sum = (int16_t)(e->rssi_sum + rssi - e->scan_rssi);
            e->scan_rssi = rssi;
        }
        return;
    }
    setup_survey_entry_t *e;
    if (*count < max) {
        e = &survey[(*count)++];
    } else {
        e = &survey[0];
        for (size_t i = 1; i < max; i++) {
            if (survey_average(&survey[i]) < survey_average(e)) {
                e = &survey[i];
            }
        }
        if (rssi <= survey_average(e)) {
            return;
        }
    }
    *e = (setup_survey_entry_t){
        .rssi_sum = rssi, .scans = 1, .last_scan = scan, .scan_rssi = rssi, .secure = secure
    };
    memcpy(e->ssid, ssid, ssid_len);
    e->ssid[ssid_len] = '\0';
}

void setup_survey_result(const setup_survey_entry_t *survey, size_t count, setup_network_t *list,
                         size_t *list_count)
{
    for (size_t i = 0; i < count; i++) {
        const setup_survey_entry_t *e = &survey[i];
        setup_networks_add(list, list_count, e->ssid, strlen(e->ssid), survey_average(e),
                           e->secure);
    }
}
