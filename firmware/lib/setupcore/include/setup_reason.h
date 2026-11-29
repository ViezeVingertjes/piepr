#pragma once

/* Why the device is in WiFi setup: asked for, or because the saved network
 * could not be used. Plain C, no ESP-IDF dependencies, unit-tested. */

typedef enum {
    SETUP_REASON_NONE,       /* entered by the user (or nothing configured) */
    SETUP_REASON_NO_CONNECT, /* saved network never reached */
    SETUP_REASON_AUTH,       /* saved network rejected the password */
} setup_reason_t;

/* "none", "no_connect" or "auth": for the log and the setup page. */
const char *setup_reason_name(setup_reason_t reason);
