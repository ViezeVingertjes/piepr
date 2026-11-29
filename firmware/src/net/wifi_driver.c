#include "net/wifi_driver.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"

void wifi_driver_init(bool nvs_available)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    if (!nvs_available) {
        init_config.nvs_enable = 0;
    }
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));
    /* No copy of the credentials in the driver's NVS, and no flash writes at
     * runtime (they stall the UART ISR's flash cache). */
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
}
