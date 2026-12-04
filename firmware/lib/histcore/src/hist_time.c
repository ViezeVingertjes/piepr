#include "hist_time.h"

/* Days before each month in a year that isn't a leap year. */
static const uint16_t DAYS_BEFORE[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };

/* 2000-2099: every fourth year is a leap year, 2000 among them. */
static bool leap(unsigned year)
{
    return year % 4 == 0;
}

static uint32_t days_before_year(unsigned year)
{
    return 365u * year + (year + 3) / 4;
}

/* Days of `year` before `month` (1 to 12). */
static uint32_t days_before_month(unsigned year, unsigned month)
{
    return DAYS_BEFORE[month - 1] + (leap(year) && month > 2 ? 1u : 0u);
}

uint32_t hist_time_minutes(const p1_time_t *t)
{
    unsigned month = t->month >= 1 && t->month <= 12 ? t->month : 1;
    uint32_t days = days_before_year(t->year) + days_before_month(t->year, month) +
                    (t->day >= 1 ? t->day - 1u : 0u);
    return days * HIST_DAY_MIN + t->hour * 60u + t->minute;
}

void hist_time_civil(uint32_t minutes, p1_time_t *out)
{
    uint32_t days = minutes / HIST_DAY_MIN;
    uint32_t in_day = minutes % HIST_DAY_MIN;
    unsigned year = (unsigned)(days / 366);
    while (days_before_year(year + 1) <= days) {
        year++;
    }
    days -= days_before_year(year);
    unsigned month = 12;
    while (days_before_month(year, month) > days) {
        month--;
    }
    days -= days_before_month(year, month);
    *out = (p1_time_t){
        .year = (uint8_t)year,
        .month = (uint8_t)month,
        .day = (uint8_t)(days + 1),
        .hour = (uint8_t)(in_day / 60),
        .minute = (uint8_t)(in_day % 60),
        .present = true,
    };
}

int64_t hist_time_instant(uint32_t minutes, bool summer)
{
    return (int64_t)minutes - (summer ? 120 : 60);
}
