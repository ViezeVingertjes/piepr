#include "host_check.h"

#include <string.h>

#include "ascii.h"

#define MDNS_SUFFIX     ".local"
#define MAX_PORT_DIGITS 5

/* Four numbers of 0 to 255 with dots between them. */
static bool is_ipv4(const char *s, size_t len)
{
    unsigned numbers = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned value = 0;
        size_t start = i;
        while (i < len && ascii_is_digit((uint8_t)s[i]) && i - start < 3) {
            value = value * 10 + (unsigned)(s[i++] - '0');
        }
        if (i == start || value > 255 || (i < len && s[i] != '.') || i + 1 == len) {
            return false;
        }
        numbers++;
    }
    return numbers == 4;
}

static bool same_ignoring_case(const char *a, const char *b, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (ascii_lower((uint8_t)a[i]) != ascii_lower((uint8_t)b[i])) {
            return false;
        }
    }
    return true;
}

bool host_check_allowed(const char *host, size_t len, const char *hostname)
{
    size_t digits = 0;
    while (digits < len && ascii_is_digit((uint8_t)host[len - 1 - digits])) {
        digits++;
    }
    if (digits < len && host[len - 1 - digits] == ':') {
        if (digits == 0 || digits > MAX_PORT_DIGITS) {
            return false;
        }
        len -= digits + 1;
    }
    if (len > 0 && host[len - 1] == '.') {
        len--;
    }
    if (is_ipv4(host, len)) {
        return true;
    }
    size_t at = strlen(hostname);
    if (len < at || !same_ignoring_case(host, hostname, at)) {
        return false;
    }
    /* "-2": the number mDNS adds when another device already has the name. */
    if (at < len && host[at] == '-') {
        size_t digits_at = ++at;
        while (at < len && ascii_is_digit((uint8_t)host[at])) {
            at++;
        }
        if (at == digits_at) {
            return false;
        }
    }
    size_t suffix_len = sizeof(MDNS_SUFFIX) - 1;
    return at == len ||
           (len - at == suffix_len && same_ignoring_case(host + at, MDNS_SUFFIX, suffix_len));
}
