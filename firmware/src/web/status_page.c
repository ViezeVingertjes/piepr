#include "web/status_page.h"

#include <stdatomic.h>
#include <stdio.h>

#include "config.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "gen/version_gen.h"
#include "meter/meter_status.h"
#include "net/mdns_announce.h"
#include "net/station.h"
#include "net/tcp_server.h"
#include "sdkconfig.h"
#include "status_json.h"
#include "web/web.h"

_Static_assert(TCP_MAX_CLIENTS + 1 + HTTP_MAX_CLIENTS + HTTPD_OWN_SOCKETS <=
                   CONFIG_LWIP_MAX_SOCKETS,
               "readers, their listener and the web server must fit lwIP's sockets: raise "
               "CONFIG_LWIP_MAX_SOCKETS in sdkconfig.defaults");
_Static_assert(HTTP_TASK_PRIO < TCP_SERVER_TASK_PRIO && HTTP_TASK_PRIO < P1_READER_TASK_PRIO,
               "the web server must not outrank the telegram stream");

_Static_assert(HTTP_PORT == 80, "redirect_to_address() leaves the port out of its URL");

#define WRONG_HOST "Ask for this device by its .local name or its IP address"

static const char *TAG = LOG_TAG_WEB;

/* Handlers run one at a time, on the server's task: one buffer, no allocation. */
static char s_json[STATUS_JSON_MAX];
static atomic_bool s_served; /* a request was answered since status_page_take_served() */

/* A request under any other name than the device's own gets nothing to read (see
 * host_check.h). Someone who came by a name their router made up is sent on to
 * the address, where everything works. */
static esp_err_t redirect_to_address(httpd_req_t *req)
{
    esp_ip4_addr_t ip;
    if (!station_ip(&ip)) {
        return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, WRONG_HOST);
    }
    char url[sizeof("http://255.255.255.255/")];
    snprintf(url, sizeof(url), "http://" IPSTR "/", IP2STR(&ip));
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", url);
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t handle_page(httpd_req_t *req)
{
    if (!web_host_allowed(req)) {
        return redirect_to_address(req);
    }
    atomic_store(&s_served, true);
    return web_send_page(req, HTTPD_200, &WEB_PAGE_STATUS);
}

static esp_err_t handle_status(httpd_req_t *req)
{
    if (!web_host_allowed(req)) {
        return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, WRONG_HOST);
    }
    atomic_store(&s_served, true);
    status_json_input_t status = {
        .firmware = FW_VERSION,
        .board = BOARD_NAME,
        .uptime_s = (uint32_t)(esp_timer_get_time() / US_PER_S),
        .readers = tcp_server_client_count(),
        .readers_max = TCP_MAX_CLIENTS,
    };
    status.has_rssi = station_rssi(&status.rssi);
    meter_status_get(&status.p1);

    size_t len = status_json(&status, s_json, sizeof(s_json));
    if (len == 0) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Status too large");
    }
    return web_send(req, HTTPD_200, "application/json", s_json, len);
}

bool status_page_take_served(void)
{
    return atomic_exchange(&s_served, false);
}

void status_page_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.task_priority = HTTP_TASK_PRIO;
    config.max_open_sockets = HTTP_MAX_CLIENTS;
    config.lru_purge_enable = true; /* a new browser replaces the one idle longest */
    /* A browser that stops mid-request holds up the other browsers this long. */
    config.recv_wait_timeout = HTTP_WAIT_S;
    config.send_wait_timeout = HTTP_WAIT_S;

    const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = handle_page },
        { .uri = "/api/status", .method = HTTP_GET, .handler = handle_status },
    };
    esp_err_t err = web_start(&config, uris, sizeof(uris) / sizeof(uris[0]));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "status page not started: %s", esp_err_to_name(err));
        return;
    }
    mdns_announce_web();
    ESP_LOGI(TAG, "status page at http://%s.local (port %d)", HOSTNAME, HTTP_PORT);
}
