#pragma once

#include <stdbool.h>

/* Normal mode: starts the web server on HTTP_PORT with the status page (/), the
 * same facts as JSON (/api/status) and the usage history (/api/history).
 * Read-only. Its task runs below the telegram stream's, so a browser never
 * delays a reader. If the server can't start, that is logged and the rest of
 * the device carries on. */
void status_page_start(void);

/* True once after a request to the page or its JSON was answered: someone is
 * looking, so traffic passes. Any task. */
bool status_page_take_served(void);
