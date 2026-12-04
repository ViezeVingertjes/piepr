#pragma once

/*
 * One record of the usage history: the meter's counters at one moment, in the 32
 * bytes that are written to flash. Plain C, no ESP-IDF dependencies, no heap;
 * unit-tested and fuzzed.
 *
 * The bytes (layout 1, little-endian):
 *    0-3   time: bits 0-26 minutes since 2000-01-01 00:00 on the meter's clock,
 *          bit 27 summer time, bits 28-31 the age of the gas reading
 *    4-19  delivered tariff 1, tariff 2, returned tariff 1, tariff 2, in Wh
 *   20-23  gas, in litres
 *   24-25  lowest_w   26-27  peak_w   (day records only)
 *   28     what is there: bits 0-4 the five counters in that order, bit 5 lowest_w,
 *          bit 6 peak_w, bit 7 a new series starts here
 *   29     the meter
 *   30-31  a checksum of bytes 0-29
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "p1_parse.h"

#define HIST_RECORD_SIZE     32
#define HIST_GAS_AGE_UNKNOWN 15    /* 75 minutes or more, or not known */
#define HIST_POWER_MAX       65535 /* what lowest_w and peak_w can hold */
#define HIST_QUARTER_GRACE_S 15    /* a time on a quarter-hour was taken this soon after it */

typedef struct {
    uint32_t minute; /* since 2000-01-01 00:00 on the meter's clock; below HIST_TIME_END */
    bool summer;
    /* The gas reading was taken at `minute` rounded down to 5 minutes, minus
     * gas_age x 5 minutes. */
    uint8_t gas_age;
    p1_num_t delivered_wh[2];
    p1_num_t returned_wh[2];
    p1_num_t gas_l;
    p1_num_t lowest_w; /* day records: the standby figure of the day before */
    p1_num_t peak_w;   /* day records: the highest quarter-hour of the day before */
    bool new_series;   /* nothing may be subtracted across this record */
    uint8_t meter;     /* hist_record_meter() */
} hist_record_t;

typedef enum {
    HIST_SLOT_EMPTY,   /* erased flash: all ones */
    HIST_SLOT_RECORD,  /* a record */
    HIST_SLOT_DAMAGED, /* anything else: half written, junk */
} hist_slot_t;

/* A value that isn't there is written as zero; lowest_w and peak_w stop at
 * HIST_POWER_MAX. */
void hist_record_pack(const hist_record_t *r, uint8_t out[HIST_RECORD_SIZE]);

/* `out` is filled in for HIST_SLOT_RECORD only. A record has a right checksum, a
 * time below HIST_TIME_END and at least one counter. */
hist_slot_t hist_record_unpack(const uint8_t in[HIST_RECORD_SIZE], hist_record_t *out);

/* Eight bits that tell one meter from another: from its name (the first line of a
 * telegram, a C string) and its equipment id when it sends one. */
uint8_t hist_record_meter(const char *name, p1_num_t equipment);

/* The record of a telegram's values. Its time is the telegram's without the
 * seconds, with one exception: a time on a quarter-hour is only given within
 * HIST_QUARTER_GRACE_S after it; later in that minute it is the next minute.
 * False without a time or without any counter. */
bool hist_record_from_values(const p1_values_t *v, uint8_t meter, hist_record_t *out);

/* hist_time_instant() of the record's time. */
int64_t hist_record_instant(const hist_record_t *r);

/* When the record's gas reading was taken, on the clock of the record's own time
 * (its summer or winter time). False without gas or when its age isn't known. */
bool hist_record_gas_minute(const hist_record_t *r, uint32_t *minute);
