#include "json_escape.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "utf8.h"

#define CONTROL_END     0x20
#define DEL             0x7F
#define UNICODE_ESCAPE  "\\u%04x"
#define UNICODE_ESC_LEN 6
#define REPLACEMENT     "\xEF\xBF\xBD" /* U+FFFD */

bool json_escape(const char *in, size_t len, char *out, size_t out_size)
{
    if (out_size == 0) {
        return false;
    }
    const uint8_t *s = (const uint8_t *)in;
    size_t o = 0;

    for (size_t i = 0; i < len;) {
        char esc[UNICODE_ESC_LEN + 1];
        const char *piece = (const char *)&s[i];
        size_t piece_len = utf8_sequence_len(&s[i], len - i);
        size_t consumed = piece_len;

        if (s[i] == '"' || s[i] == '\\') {
            piece = s[i] == '"' ? "\\\"" : "\\\\";
            piece_len = 2;
        } else if (s[i] < CONTROL_END || s[i] == DEL) {
            snprintf(esc, sizeof(esc), UNICODE_ESCAPE, s[i]);
            piece = esc;
            piece_len = UNICODE_ESC_LEN;
        } else if (piece_len == 0) {
            piece = REPLACEMENT;
            piece_len = sizeof(REPLACEMENT) - 1;
            consumed = 1;
        }

        if (o + piece_len >= out_size) {
            out[0] = '\0';
            return false;
        }
        memcpy(&out[o], piece, piece_len);
        o += piece_len;
        i += consumed;
    }
    out[o] = '\0';
    return true;
}
