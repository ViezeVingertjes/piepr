#include <stdio.h>

#include "config.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gen/version_gen.h"
#include "meter/history.h"
#include "meter/p1_reader.h"
#include "net/mdns_announce.h"
#include "net/saved_network.h"
#include "net/station.h"
#include "net/tcp_server.h"
#include "nvs_flash.h"
#include "recovery.h"
#include "sdkconfig.h"
#include "setup/setup_portal.h"
#include "setup/setup_request.h"
#include "setup_reason.h"
#include "supervisor.h"
#include "ui/setup_button.h"
#include "ui/status_led.h"
#include "web/status_page.h"

#define SUPERVISOR_PERIOD_S 5
_Static_assert(SUPERVISOR_PERIOD_S < CONFIG_ESP_TASK_WDT_TIMEOUT_S,
               "supervisor must feed the watchdog");

static const char *TAG = LOG_TAG_MAIN;

/* Never boot-loops on NVS: when it can't be opened it is erased and opened again,
 * and if that fails too the device runs without it. Out of memory is the one
 * error that says nothing about what is stored: then nothing is erased, and the
 * saved network is still there after the restart that follows. */
static bool nvs_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK && err != ESP_ERR_NO_MEM) {
        ESP_LOGW(TAG, "nvs init failed (%s), erasing", esp_err_to_name(err));
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs unavailable (%s): setup portal disabled", esp_err_to_name(err));
        return false;
    }
    return true;
}

static void log_heartbeat(void)
{
    char rssi_txt[16] = "n/a";
    int rssi;
    if (station_rssi(&rssi)) {
        snprintf(rssi_txt, sizeof(rssi_txt), "%d dBm", rssi);
    }
    ESP_LOGI(TAG,
             "fw %s, uptime %llds, clients %u/%d, heap free %u (min %u, largest block %u), "
             "rssi %s",
             FW_VERSION, esp_timer_get_time() / US_PER_S, tcp_server_client_count(),
             TCP_MAX_CLIENTS, (unsigned)esp_get_free_heap_size(),
             (unsigned)esp_get_minimum_free_heap_size(),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), rssi_txt);
}

/* Returns true once recovery is settled: connected, or setup requested. */
static bool check_recovery(const char *ssid)
{
    unsigned uptime_s = (unsigned)(esp_timer_get_time() / US_PER_S);
    setup_reason_t reason =
        recovery_check(station_ever_connected(), station_auth_failures(), uptime_s);
    if (reason != SETUP_REASON_NONE) {
        ESP_LOGW(TAG, "recovery (%s) for \"%s\": starting WiFi setup", setup_reason_name(reason),
                 ssid);
        setup_request_restart(reason, ssid);
    }
    return reason != SETUP_REASON_NONE || station_ever_connected();
}

/* Normal mode; never returns. The restart rules are supervisor.h's. With
 * `recovery_ssid`, offers WiFi setup when that network can't be used. */
static void supervise(const char *recovery_ssid)
{
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
    supervisor_t state = { 0 };
    int since_heartbeat_s = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(SUPERVISOR_PERIOD_S * 1000));
        esp_task_wdt_reset();

        if (recovery_ssid != NULL && check_recovery(recovery_ssid)) {
            recovery_ssid = NULL;
        }

        const supervisor_input_t now = {
            .wifi_connected = station_connected(),
            .clients = tcp_server_client_count(),
            .page_served = status_page_take_served(),
            .largest_free_block = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
        };
        switch (supervisor_step(&state, &now, SUPERVISOR_PERIOD_S)) {
        case SUPERVISOR_OK:
            break;
        case SUPERVISOR_RESTART_OFFLINE:
            ESP_LOGE(TAG, "no WiFi for %u s, restarting", state.offline_s);
            esp_restart();
        case SUPERVISOR_RESTART_NO_CLIENTS:
            ESP_LOGE(TAG, "no readers for %u s while online, restarting", state.no_client_s);
            esp_restart();
        case SUPERVISOR_RESTART_HEAP:
            ESP_LOGE(TAG, "heap exhausted (largest block %u), restarting",
                     (unsigned)now.largest_free_block);
            esp_restart();
        }

        since_heartbeat_s += SUPERVISOR_PERIOD_S;
        if (since_heartbeat_s >= HEARTBEAT_PERIOD_S) {
            since_heartbeat_s = 0;
            log_heartbeat();
        }
    }
}

/* Piepr's own modules log at INFO; ESP-IDF's components start at warnings
 * (see sdkconfig.defaults). */
static void set_log_levels(void)
{
    static const char *const OWN[] = LOG_TAGS;
    for (size_t i = 0; i < sizeof(OWN) / sizeof(OWN[0]); i++) {
        esp_log_level_set(OWN[i], ESP_LOG_INFO);
    }
}

/* Why the device started, in a word; `*trouble` when it wasn't on purpose. */
static const char *start_reason(esp_reset_reason_t reason, bool *trouble)
{
    *trouble = false;
    switch (reason) {
    case ESP_RST_PANIC:
    case ESP_RST_CPU_LOCKUP:
        *trouble = true;
        return "a crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
        *trouble = true;
        return "a hang (watchdog)";
    case ESP_RST_BROWNOUT:
    case ESP_RST_PWR_GLITCH:
        *trouble = true;
        return "a power dip";
    case ESP_RST_EFUSE:
        *trouble = true;
        return "a chip settings error";
    case ESP_RST_POWERON:
        return "power-on";
    case ESP_RST_SW:
        return "a restart";
    case ESP_RST_USB:
        return "a reset over USB";
    default:
        return "a reset";
    }
}

/* Every UI_TICK_MS: the light shows the connection, the button is looked at. */
static void ui_tick(void *arg)
{
    (void)arg;
    status_led_tick(station_connected());
    setup_button_poll();
}

static void start_ui_tick(void)
{
    esp_timer_handle_t timer;
    const esp_timer_create_args_t timer_args = { .callback = ui_tick, .name = "ui_tick" };
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, UI_TICK_MS * 1000));
}

static void flicker_led(const uint8_t *telegram, size_t len)
{
    (void)telegram;
    (void)len;
    status_led_flicker();
}

/* Who gets each valid telegram, in this order: the programs on the telegram
 * port first, so nothing else can hold a telegram up. */
static const p1_reader_sink_t TELEGRAM_SINKS[] = { tcp_server_broadcast, flicker_led };

void app_main(void)
{
    set_log_levels();
    esp_reset_reason_t reset = esp_reset_reason();
    bool trouble;
    const char *why = start_reason(reset, &trouble);
    ESP_LOG_LEVEL(trouble ? ESP_LOG_WARN : ESP_LOG_INFO, TAG,
                  "piepr %s on %s starting after %s (reset reason %d)", FW_VERSION, BOARD_NAME, why,
                  (int)reset);

    bool nvs_ok = nvs_init();
    setup_reason_t setup_reason;
    char setup_ssid[WIFI_SSID_MAX_LEN + 1];
    bool setup_requested = setup_request_take(&setup_reason, setup_ssid);
    wifi_credentials_t creds;
    bool has_wifi = saved_network_load(nvs_ok, &creds);
    status_led_init();
    start_ui_tick();

    /* The setup portal needs NVS to store what the user enters. */
    if (nvs_ok && (setup_requested || !has_wifi)) {
        setup_portal_run(has_wifi, setup_reason, setup_ssid);
    }

    /* Without NVS this runs unconnected; the supervisor then restarts every
     * SUPERVISOR_OFFLINE_RESTART_S to retry NVS. */
    station_start(nvs_ok, has_wifi ? &creds : NULL);
    mdns_announce_start();
    tcp_server_start();
    history_start();
    p1_reader_start(TELEGRAM_SINKS, sizeof(TELEGRAM_SINKS) / sizeof(TELEGRAM_SINKS[0]));
    status_page_start();
    if (nvs_ok) {
        setup_button_init();
    }
    /* Recovery needs NVS (to store what the user enters) and a network to give up on. */
    supervise(nvs_ok && has_wifi ? creds.ssid : NULL);
}
