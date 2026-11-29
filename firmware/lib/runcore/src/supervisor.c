#include "supervisor.h"

supervisor_verdict_t supervisor_step(supervisor_t *s, const supervisor_input_t *in,
                                     unsigned period_s)
{
    s->offline_s = in->wifi_connected ? 0 : s->offline_s + period_s;
    s->had_client = s->had_client || in->clients > 0;
    bool deserted = s->had_client && in->clients == 0 && in->wifi_connected && !in->page_served;
    s->no_client_s = deserted ? s->no_client_s + period_s : 0;

    if (s->offline_s >= SUPERVISOR_OFFLINE_RESTART_S) {
        return SUPERVISOR_RESTART_OFFLINE;
    }
    if (s->no_client_s >= SUPERVISOR_NO_CLIENT_RESTART_S) {
        return SUPERVISOR_RESTART_NO_CLIENTS;
    }
    if (in->largest_free_block < SUPERVISOR_MIN_HEAP_BLOCK) {
        return SUPERVISOR_RESTART_HEAP;
    }
    return SUPERVISOR_OK;
}
