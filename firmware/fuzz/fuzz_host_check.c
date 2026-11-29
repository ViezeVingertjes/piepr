/* libFuzzer harness: arbitrary Host headers into host_check_allowed. Run: fuzz/run.sh host_check */
#include <assert.h>
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "host_check.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    /* An exact-size copy: a read past the end is caught. */
    char *host = malloc(size ? size : 1);
    char *upper = malloc(size ? size : 1);
    memcpy(host, data, size);
    for (size_t i = 0; i < size; i++) {
        upper[i] = (char)toupper(data[i]);
    }

    bool allowed = host_check_allowed(host, size, "piepr");
    assert(allowed == host_check_allowed(upper, size, "piepr")); /* capitals make no difference */
    if (allowed) {
        /* Only a name or an address gets through: nothing that could carry markup,
         * spaces or control bytes. */
        for (size_t i = 0; i < size; i++) {
            assert(isalnum(data[i]) || data[i] == '.' || data[i] == ':' || data[i] == '-');
        }
    }
    free(host);
    free(upper);
    return 0;
}
