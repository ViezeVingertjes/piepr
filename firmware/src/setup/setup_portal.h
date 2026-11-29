#pragma once

#include <stdbool.h>

#include "setup_reason.h"

/* The setup boot: only the hotspot SETUP_AP_SSID, the setup page and what makes
 * a phone open it. Never returns; left by a restart. The page shows `reason` for
 * the network `reason_ssid`, which must stay valid. has_wifi: a network is
 * saved, so return to normal mode SETUP_TIMEOUT_S (SETUP_TIMEOUT_AFTER_RECOVERY_S when
 * `reason` says recovery came here) after the last page activity; otherwise wait
 * for a save. */
void setup_portal_run(bool has_wifi, setup_reason_t reason, const char *reason_ssid)
    __attribute__((noreturn));
