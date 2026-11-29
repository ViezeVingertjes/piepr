#pragma once

#include <stddef.h>
#include <stdint.h>

/* Someone who wants every valid telegram, complete, as the meter sent it. Called
 * on the reader's task: it must not wait. */
typedef void (*p1_telegram_sink_t)(const uint8_t *telegram, size_t len);

/* Installs the UART on the board's P1 pin (inverted, 115200 8N1) and starts the
 * reader task. Each valid telegram goes to `sinks` in order, then to
 * meter_status; `sinks` must stay valid. */
void p1_reader_start(const p1_telegram_sink_t *sinks, size_t count);
