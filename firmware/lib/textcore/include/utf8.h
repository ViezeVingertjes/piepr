#pragma once

/* Checks bytes from outside (network names) for being UTF-8. Plain C, no
 * ESP-IDF dependencies, unit-tested. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Length of the character at `s`, of which `avail` (at least 1) bytes may be
 * read: 1 for ASCII, 2 to 4 for a valid, shortest-form sequence (no surrogates,
 * at most U+10FFFF), 0 when the byte at `s` doesn't start one. */
size_t utf8_sequence_len(const uint8_t *s, size_t avail);

/* True when all `len` bytes are valid, shortest-form UTF-8. */
bool utf8_valid(const char *in, size_t len);
