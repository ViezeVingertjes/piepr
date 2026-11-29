#include "utf8.h"

static bool is_continuation(uint8_t b)
{
    return (b & 0xC0) == 0x80;
}

size_t utf8_sequence_len(const uint8_t *s, size_t avail)
{
    uint8_t lead = s[0];
    size_t len;
    uint8_t second_min = 0x80;
    uint8_t second_max = 0xBF;

    if (lead < 0x80) {
        return 1;
    }
    if (lead >= 0xC2 && lead <= 0xDF) {
        len = 2;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        len = 3;
        if (lead == 0xE0) {
            second_min = 0xA0; /* overlong */
        } else if (lead == 0xED) {
            second_max = 0x9F; /* surrogates */
        }
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        len = 4;
        if (lead == 0xF0) {
            second_min = 0x90; /* overlong */
        } else if (lead == 0xF4) {
            second_max = 0x8F; /* above U+10FFFF */
        }
    } else {
        return 0;
    }
    if (avail < len || s[1] < second_min || s[1] > second_max) {
        return 0;
    }
    for (size_t i = 2; i < len; i++) {
        if (!is_continuation(s[i])) {
            return 0;
        }
    }
    return len;
}

bool utf8_valid(const char *in, size_t len)
{
    const uint8_t *s = (const uint8_t *)in;
    for (size_t i = 0; i < len;) {
        size_t n = utf8_sequence_len(&s[i], len - i);
        if (n == 0) {
            return false;
        }
        i += n;
    }
    return true;
}
