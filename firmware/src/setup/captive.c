#include "setup/captive.h"

#include <string.h>

#include "captive_dns.h"
#include "config.h"
#include "dhcpserver/dhcpserver.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#define DNS_PORT             53
#define DNS_TASK_STACK       (3072 + 2 * CAPTIVE_DNS_MAX_PACKET)
#define DNS_TASK_PRIO        4
#define DNS_ERROR_BACKOFF_MS 100

static const char *TAG = LOG_TAG_SETUP;

static uint8_t s_ip[4]; /* the hotspot's own address, the answer to every name */

/* ESP-IDF's DHCP server offers no DNS server by default; without one a phone's
 * connectivity check never reaches our DNS, it decides "no internet" and
 * leaves. Offer our own address, plus the portal URL (option 114, RFC 8910). */
static void configure_dhcp(esp_netif_t *ap, const esp_netif_ip_info_t *ip, const char *url)
{
    esp_netif_dns_info_t dns = { .ip = { .u_addr.ip4 = ip->ip, .type = ESP_IPADDR_TYPE_V4 } };
    dhcps_offer_t offer_dns = OFFER_DNS;

    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_stop(ap));
    ESP_ERROR_CHECK(esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER,
                                           &offer_dns, sizeof(offer_dns)));
    ESP_ERROR_CHECK(esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &dns));
    ESP_ERROR_CHECK(esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI,
                                           (void *)url, strlen(url)));
    ESP_ERROR_CHECK(esp_netif_dhcps_start(ap));
}

static void dns_task(void *arg)
{
    (void)arg;
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in addr = { .sin_family = AF_INET,
                                .sin_port = htons(DNS_PORT),
                                .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (fd < 0 || bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "DNS socket failed: errno %d (portal still works via its IP)", errno);
        if (fd >= 0) {
            close(fd);
        }
        vTaskDelete(NULL);
        return;
    }

    uint8_t query[CAPTIVE_DNS_MAX_PACKET];
    uint8_t reply[CAPTIVE_DNS_MAX_PACKET];
    for (;;) {
        struct sockaddr_in peer;
        socklen_t plen = sizeof(peer);
        int n = recvfrom(fd, query, sizeof(query), 0, (struct sockaddr *)&peer, &plen);
        if (n < 0) {
            vTaskDelay(pdMS_TO_TICKS(DNS_ERROR_BACKOFF_MS)); /* never spin on a broken socket */
            continue;
        }
        size_t len = captive_dns_reply(query, (size_t)n, s_ip, reply, sizeof(reply));
        if (len > 0) {
            sendto(fd, reply, len, 0, (struct sockaddr *)&peer, plen);
        }
    }
}

void captive_start(esp_netif_t *ap, const esp_netif_ip_info_t *ip, const char *url)
{
    memcpy(s_ip, &ip->ip.addr, sizeof(s_ip));
    configure_dhcp(ap, ip, url);
    BaseType_t ok = xTaskCreate(dns_task, "setup_dns", DNS_TASK_STACK, NULL, DNS_TASK_PRIO, NULL);
    configASSERT(ok == pdPASS);
}
