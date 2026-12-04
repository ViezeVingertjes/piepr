#include "hist_budget.h"

void hist_budget_init(hist_budget_t *b, uint32_t period_s, uint32_t now_s)
{
    *b = (hist_budget_t){ .room = HIST_BUDGET_ROOM,
                          .since_s = now_s,
                          .half_period_s = period_s / 2 > 0 ? period_s / 2 : 1 };
}

bool hist_budget_take(hist_budget_t *b, uint32_t now_s)
{
    uint32_t gained = (now_s - b->since_s) / b->half_period_s; /* right across a wrap too */
    if (gained >= (uint32_t)(HIST_BUDGET_ROOM - b->room)) {
        b->room = HIST_BUDGET_ROOM; /* full: the wait starts when one is taken */
        b->since_s = now_s;
    } else {
        b->room = (uint8_t)(b->room + gained);
        b->since_s += gained * b->half_period_s;
    }
    if (b->room == 0) {
        return false;
    }
    b->room--;
    return true;
}
