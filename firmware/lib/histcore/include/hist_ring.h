#pragma once

/*
 * A ring of flash sectors that records are appended to: when it is full, the
 * oldest sector is erased to make room. Nothing is ever changed in place, and
 * nothing is remembered between starts but what the flash holds. Plain C, no
 * ESP-IDF dependencies, no heap; unit-tested (power cuts included) and fuzzed.
 *
 * A sector is a header in its first slot and HIST_RECORDS_PER_SECTOR slots of
 * one record each. The header (layout 1, little-endian):
 *    0-3   "PHIS"
 *    4     the layout of the sector: HIST_LAYOUT
 *    5     which ring this sector is of
 *    6     the size of a record
 *    7     0
 *    8-11  the sector's sequence number: 1 for the first sector ever started, one
 *          more for each next; sector (number - 1) % sectors of the ring holds it
 *   12-29  0
 *   30-31  a checksum of bytes 0-29
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hist_record.h"

#define HIST_SECTOR_SIZE        4096
#define HIST_RECORDS_PER_SECTOR (HIST_SECTOR_SIZE / HIST_RECORD_SIZE - 1)
#define HIST_LAYOUT             1
#define HIST_WRITE_TRIES        3 /* slots tried for one record when a write doesn't stick */
/* The last sequence number a sector can have: at a sector of quarters a day and a
 * third, more than a million years away. After it nothing is written. */
#define HIST_SEQ_MAX 0x7FFFFFFFu

/* The flash, by byte offset. Each returns false when it failed. */
typedef struct {
    bool (*read)(void *ctx, uint32_t offset, void *out, size_t len);
    bool (*write)(void *ctx, uint32_t offset, const void *data, size_t len);
    bool (*erase)(void *ctx, uint32_t offset); /* the sector that starts at offset */
    void *ctx;
} hist_flash_t;

typedef enum {
    HIST_RING_OK,
    HIST_RING_FOREIGN, /* a sector in a layout this code doesn't know: the ring is left alone */
    HIST_RING_IO,      /* the flash couldn't be read */
} hist_ring_status_t;

typedef struct {
    hist_flash_t flash;
    uint32_t base;   /* where the ring's first sector starts */
    uint8_t sectors; /* at least 2 */
    uint8_t id;
    hist_ring_status_t status;
    uint32_t seq; /* the sector being written; 0: none yet */
    uint8_t slot; /* the next slot to write in it, from 1; past the last one: it is full */
} hist_ring_t;

/* A place to read on from. */
typedef struct {
    uint32_t seq;
    uint8_t slot;
} hist_cursor_t;

/* Finds where the ring stands. Anything in its sectors that isn't a sector of this
 * ring is free space, erased when its turn comes. Returns the ring's status; a
 * ring that isn't HIST_RING_OK takes no records and gives none. */
hist_ring_status_t hist_ring_open(hist_ring_t *ring, const hist_flash_t *flash, uint32_t base,
                                  uint8_t sectors, uint8_t id);

/* Writes `record` after the last one and reads it back. False when it isn't on
 * flash: the caller tries again when the next record is due. */
bool hist_ring_append(hist_ring_t *ring, const hist_record_t *record);

/* Where to start reading for at most the newest `slots` slots (UINT32_MAX:
 * everything the ring holds). */
hist_cursor_t hist_ring_cursor(const hist_ring_t *ring, uint32_t slots);

/* Up to `max` records from `cursor` on, oldest first, and moves the cursor past
 * them; fewer than `max`, in the end 0, when there are no more. Appending between
 * two calls is fine: a cursor whose sector was started anew goes on with the
 * oldest sector there is. */
size_t hist_ring_read(const hist_ring_t *ring, hist_cursor_t *cursor, hist_record_t *out,
                      size_t max);

/* The newest record, if there is one. */
bool hist_ring_newest(const hist_ring_t *ring, hist_record_t *out);
