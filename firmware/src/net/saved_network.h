#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "wifi_credentials.h"

/* Credentials saved through the setup portal; false when none are saved. */
bool saved_network_load(bool nvs_available, wifi_credentials_t *out);

/* Stores credentials in NVS; used from the next boot on. */
esp_err_t saved_network_save(const wifi_credentials_t *creds);
