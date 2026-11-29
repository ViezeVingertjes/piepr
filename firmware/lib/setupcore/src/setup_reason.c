#include "setup_reason.h"

const char *setup_reason_name(setup_reason_t reason)
{
    switch (reason) {
    case SETUP_REASON_NO_CONNECT:
        return "no_connect";
    case SETUP_REASON_AUTH:
        return "auth";
    case SETUP_REASON_NONE:
    default:
        return "none";
    }
}
