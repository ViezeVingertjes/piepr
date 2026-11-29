#pragma once

#include <stdbool.h>

/* Brings up the network stack and the WiFi driver, once per boot, for the station
 * (normal mode) or the setup hotspot. nvs_available = false runs without NVS (the
 * radio calibration is then not cached). */
void wifi_driver_init(bool nvs_available);
