#include "setup/setup_request.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"

#define REQUEST_MAGIC 0x50315334u /* "P1S4": bump when request_t changes */

static const char *TAG = LOG_TAG_SETUP;

typedef struct {
    uint32_t magic;
    uint8_t reason; /* setup_reason_t */
    char ssid[WIFI_SSID_MAX_LEN + 1];
} request_t;

/* Kept through esp_restart(); random bytes after power-up. */
static RTC_NOINIT_ATTR request_t s_request;
static atomic_bool s_requested;

void setup_request_restart(setup_reason_t reason, const char *ssid)
{
    if (atomic_exchange(&s_requested, true)) {
        return;
    }
    s_request.reason = (uint8_t)reason;
    snprintf(s_request.ssid, sizeof(s_request.ssid), "%s", ssid != NULL ? ssid : "");
    s_request.magic = REQUEST_MAGIC;
    ESP_LOGW(TAG, "restarting into setup mode");
    esp_restart();
}

bool setup_request_take(setup_reason_t *reason, char ssid[WIFI_SSID_MAX_LEN + 1])
{
    bool requested = esp_reset_reason() == ESP_RST_SW && s_request.magic == REQUEST_MAGIC;
    s_request.magic = 0;
    bool known = requested && s_request.reason <= SETUP_REASON_AUTH;
    *reason = known ? (setup_reason_t)s_request.reason : SETUP_REASON_NONE;
    snprintf(ssid, WIFI_SSID_MAX_LEN + 1, "%.*s", WIFI_SSID_MAX_LEN,
             *reason != SETUP_REASON_NONE ? s_request.ssid : "");
    return requested;
}
