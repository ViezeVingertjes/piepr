#pragma once

#include <stddef.h>
#include <stdint.h>

#include "p1_framer.h"
#include "p1_status.h"

/* What is known about the meter: the counts since start and the values of the
 * last valid telegram. The reader (p1_reader.c) writes, any task may ask. */

void meter_status_init(void);

/* A valid telegram arrived: counts it, keeps its values and hands them to the
 * usage history (history.h). */
void meter_status_keep(const uint8_t *telegram, size_t len);

/* A telegram was rejected; `why` is the framer's result for it. */
void meter_status_reject(p1_framer_result_t why);

/* The serial line lost bytes or went silent mid-byte. */
void meter_status_uart_error(void);

/* Everything as it was at one moment. Never waits longer than a copy of the
 * values takes. */
void meter_status_get(p1_status_t *out);
