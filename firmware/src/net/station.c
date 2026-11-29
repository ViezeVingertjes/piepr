#include "net/station.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "net/wifi_driver.h"

_Static_assert(WIFI_SSID_MAX_LEN <= MAX_SSID_LEN && WIFI_PASS_MAX_LEN < MAX_PASSPHRASE_LEN,
               "wifi_form limits must fit the ESP-IDF config fields");
#define BACKOFF_MIN_US (1 * US_PER_S)
#define BACKOFF_MAX_US (30 * US_PER_S)
#define RETRY_TEXT_MAX 32

static const char *TAG = LOG_TAG_NET;

static atomic_bool s_connected = false;
static atomic_bool s_ever_connected = false;
/* Consecutive auth-type disconnects; reset by any other outcome. */
static atomic_uint s_auth_failures;
/* Attempts that failed in a row since the last connection (or since start-up). */
static atomic_uint s_failed_attempts;
static esp_timer_handle_t s_reconnect_timer;
static esp_netif_t *s_netif;
static _Atomic int64_t s_backoff_us = BACKOFF_MIN_US; /* event task + esp_timer task */

#define NO_RETRY (-1)

/* Returns the seconds until the next attempt, for the caller's log line, or
 * NO_RETRY when none could be scheduled. */
static int schedule_reconnect(void)
{
    int64_t delay = atomic_load(&s_backoff_us);
    atomic_store(&s_backoff_us, delay * 2 > BACKOFF_MAX_US ? BACKOFF_MAX_US : delay * 2);

    esp_timer_stop(s_reconnect_timer);
    esp_err_t err = esp_timer_start_once(s_reconnect_timer, (uint64_t)delay);
    if (err != ESP_OK) {
        /* The supervisor restarts the device if WiFi stays down. */
        ESP_LOGE(TAG, "reconnect timer failed: %s", esp_err_to_name(err));
        return NO_RETRY;
    }
    return (int)(delay / US_PER_S);
}

/* "; retrying in 4 s" for the end of a log line, or that there is no retry. */
static const char *retry_text(int retry_s, char *buf, size_t size)
{
    if (retry_s == NO_RETRY) {
        return "; no retry scheduled";
    }
    snprintf(buf, size, "; retrying in %d s", retry_s);
    return buf;
}

/* A rejected attempt produces no DISCONNECTED event: without this retry the
 * reconnect chain would stop for good. */
static void connect_or_retry(void)
{
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        char retry[RETRY_TEXT_MAX];
        int retry_s = schedule_reconnect();
        ESP_LOGW(TAG, "connect failed: %s%s", esp_err_to_name(err),
                 retry_text(retry_s, retry, sizeof(retry)));
    }
}

static void reconnect_cb(void *arg)
{
    (void)arg;
    connect_or_retry();
}

/* Reasons that mean "the network was found but rejected us": a wrong password,
 * or a link too weak to finish the handshake. */
static bool is_auth_failure(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
    case WIFI_REASON_802_1X_AUTH_FAILED:
        return true;
    default:
        return false;
    }
}

/* A few words for the reasons a user can do something about; NULL for the
 * others, which are logged by number only. */
static const char *reason_text(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
        return "network not found";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        return "network found, but its security does not fit";
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        return "network found, but too weak";
    /* A weak link fails the same way as a wrong password does, also on a
     * single attempt that the next one makes good. */
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        return "sign-in failed: wrong password or weak signal";
    case WIFI_REASON_BEACON_TIMEOUT:
        return "access point stopped answering";
    case WIFI_REASON_ASSOC_FAIL:
        return "access point refused the connection";
    case WIFI_REASON_AUTH_EXPIRE:
        return "sign-in expired";
    case WIFI_REASON_ASSOC_LEAVE:
        return "left the network";
    case WIFI_REASON_CONNECTION_FAIL:
        return "could not connect";
    default:
        return NULL;
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        connect_or_retry();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = data;
        bool was_connected = atomic_exchange(&s_connected, false);
        unsigned failed = was_connected ? 0 : atomic_fetch_add(&s_failed_attempts, 1) + 1;
        if (was_connected) {
            atomic_store(&s_failed_attempts, 0);
        }
        if (is_auth_failure(d->reason)) {
            atomic_fetch_add(&s_auth_failures, 1);
        } else {
            atomic_store(&s_auth_failures, 0);
        }
        char retry[RETRY_TEXT_MAX];
        int retry_s = schedule_reconnect();
        if (failed == 1) {
            /* One attempt that doesn't get through is normal, above all right after
             * a reset, when the access point still holds the previous session. */
            ESP_LOGI(TAG, "not connected yet (reason %d)%s", d->reason,
                     retry_text(retry_s, retry, sizeof(retry)));
        } else {
            const char *why = reason_text(d->reason);
            ESP_LOGW(TAG, "disconnected (reason %d%s%s)%s", d->reason, why != NULL ? ": " : "",
                     why != NULL ? why : "", retry_text(retry_s, retry, sizeof(retry)));
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        atomic_store(&s_connected, true);
        atomic_store(&s_ever_connected, true);
        atomic_store(&s_auth_failures, 0);
        atomic_store(&s_failed_attempts, 0);
        atomic_store(&s_backoff_us, BACKOFF_MIN_US);
        int rssi;
        if (station_rssi(&rssi)) {
            ESP_LOGI(TAG, "connected, ip=" IPSTR ", signal %d dBm", IP2STR(&e->ip_info.ip), rssi);
        } else {
            ESP_LOGI(TAG, "connected, ip=" IPSTR, IP2STR(&e->ip_info.ip));
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        atomic_store(&s_connected, false);
        ESP_LOGW(TAG, "lost IP address, reconnecting");
        esp_wifi_disconnect(); /* the DISCONNECTED event starts a fresh connect */
    }
}

void station_start(bool nvs_available, const wifi_credentials_t *creds)
{
    wifi_driver_init(nvs_available);
    s_netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_netif_set_hostname(s_netif, HOSTNAME));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    if (creds != NULL) {
        const esp_timer_create_args_t timer_args = { .callback = reconnect_cb,
                                                     .name = "wifi_reconnect" };
        ESP_ERROR_CHECK(esp_timer_create(&timer_args, &s_reconnect_timer));

        wifi_config_t sta_config = {
            .sta = {
                .threshold.authmode = creds->pass[0] == '\0' ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK,
                /* Strongest AP for the SSID (mesh/repeaters), not the first found. */
                .scan_method = WIFI_ALL_CHANNEL_SCAN,
                .sort_method = WIFI_CONNECT_AP_BY_SIGNAL,
            },
        };
        memcpy(sta_config.sta.ssid, creds->ssid, strlen(creds->ssid));
        memcpy(sta_config.sta.password, creds->pass, strlen(creds->pass));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));

        ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
        ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
        ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_event, NULL));
        ESP_LOGI(TAG, "connecting to \"%s\"", creds->ssid);
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    /* USB powered: always listening gives predictable latency and avoids AP
     * power-save quirks on a marginal link (~0.3 W). */
    esp_wifi_set_ps(WIFI_PS_NONE);
}

bool station_connected(void)
{
    return atomic_load(&s_connected);
}

bool station_ever_connected(void)
{
    return atomic_load(&s_ever_connected);
}

unsigned station_auth_failures(void)
{
    return atomic_load(&s_auth_failures);
}

bool station_ip(esp_ip4_addr_t *ip)
{
    esp_netif_ip_info_t info;
    if (!station_connected() || esp_netif_get_ip_info(s_netif, &info) != ESP_OK) {
        return false;
    }
    *ip = info.ip;
    return true;
}

bool station_rssi(int *rssi)
{
    return station_connected() && esp_wifi_sta_get_rssi(rssi) == ESP_OK;
}
