#include "hist_minutes.h"

#include "hist_time.h"

static uint16_t mean(uint64_t sum, uint32_t n)
{
    uint64_t m = (sum + n / 2) / n;
    return m > UINT16_MAX ? UINT16_MAX : (uint16_t)m;
}

/* Puts the minute that was being added up with the finished ones. */
static void finish(hist_minutes_t *m)
{
    m->done[m->next] = (hist_minute_t){ .minute = m->minute,
                                        .summer = m->summer,
                                        .delivered_w = mean(m->delivered_sum, m->telegrams),
                                        .returned_w = mean(m->returned_sum, m->telegrams) };
    m->next = (uint8_t)((m->next + 1) % HIST_MINUTES);
    if (m->count < HIST_MINUTES) {
        m->count++;
    }
    m->running = false;
}

void hist_minutes_add(hist_minutes_t *m, const p1_values_t *v)
{
    if (!v->time.present) {
        return;
    }
    uint32_t minute = hist_time_minutes(&v->time);
    if (m->running) {
        int64_t ahead =
            hist_time_instant(minute, v->time.summer) - hist_time_instant(m->minute, m->summer);
        if (ahead < 0 || ahead > HIST_MINUTES) {
            *m = (hist_minutes_t){ 0 };
        } else if (ahead > 0) {
            finish(m);
        }
    }
    if (!m->running) {
        m->running = true;
        m->minute = minute;
        m->summer = v->time.summer;
        m->telegrams = 0;
        m->delivered_sum = m->returned_sum = 0;
    }
    m->telegrams++;
    m->delivered_sum += v->power_delivered_w.present ? v->power_delivered_w.value : 0;
    m->returned_sum += v->power_returned_w.present ? v->power_returned_w.value : 0;
}

size_t hist_minutes_get(const hist_minutes_t *m, hist_minute_t out[HIST_MINUTES])
{
    for (size_t i = 0; i < m->count; i++) {
        out[i] = m->done[((size_t)m->next + HIST_MINUTES - m->count + i) % HIST_MINUTES];
    }
    return m->count;
}
