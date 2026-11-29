#pragma once

/*
 * Whether a request was meant for this device. A page on the internet can make
 * a browser on the home network ask the device for its readings under a name
 * of the page's own (DNS rebinding); it cannot do that under the device's own
 * name or an address. Plain C, no ESP-IDF dependencies, unit-tested and fuzzed.
 */

#include <stdbool.h>
#include <stddef.h>

/* True when `host` (a Host header, `len` bytes) can only mean a device like this
 * one on the local network: an IPv4 address, `hostname`, or `hostname` + ".local";
 * in any case, with an optional closing dot and an optional ":port" of 1 to 5
 * digits. The name may end in "-2" or another number, which mDNS adds when two
 * devices want the same name. */
bool host_check_allowed(const char *host, size_t len, const char *hostname);
