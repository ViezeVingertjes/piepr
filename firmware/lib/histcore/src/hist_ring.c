#include "hist_ring.h"

#include <string.h>

#include "hist_bytes.h"

#define SLOT_FULL   (HIST_RECORDS_PER_SECTOR + 1) /* ring->slot when its sector is full */
#define READ_RUN    8                             /* slots read from flash in one go */
#define HEADER_SEED 0x4853u /* a record's checksum never fits a header, nor the other way */

static const uint8_t MAGIC[4] = { 'P', 'H', 'I', 'S' };

typedef enum {
    SECTOR_FREE, /* not a sector of this ring */
    SECTOR_OURS,
    SECTOR_FOREIGN, /* a layout this code doesn't know */
    SECTOR_IO,
} sector_t;

static uint32_t sector_offset(const hist_ring_t *ring, uint32_t seq)
{
    return ring->base + (seq - 1) % ring->sectors * HIST_SECTOR_SIZE;
}

static uint32_t slot_offset(const hist_ring_t *ring, uint32_t seq, unsigned slot)
{
    return sector_offset(ring, seq) + slot * HIST_RECORD_SIZE;
}

static bool flash_read(const hist_ring_t *ring, uint32_t offset, uint8_t out[HIST_RECORD_SIZE])
{
    return ring->flash.read(ring->flash.ctx, offset, out, HIST_RECORD_SIZE);
}

/* Writes a slot and reads it back. */
static bool flash_write(const hist_ring_t *ring, uint32_t offset,
                        const uint8_t in[HIST_RECORD_SIZE])
{
    uint8_t back[HIST_RECORD_SIZE];
    return ring->flash.write(ring->flash.ctx, offset, in, HIST_RECORD_SIZE) &&
           flash_read(ring, offset, back) && memcmp(in, back, HIST_RECORD_SIZE) == 0;
}

static void pack_header(const hist_ring_t *ring, uint32_t seq, uint8_t out[HIST_RECORD_SIZE])
{
    memset(out, 0, HIST_RECORD_SIZE);
    memcpy(out, MAGIC, sizeof(MAGIC));
    out[4] = HIST_LAYOUT;
    out[5] = ring->id;
    out[6] = HIST_RECORD_SIZE;
    put_u32(out + 8, seq);
    put_u16(out + HIST_CRC_AT, slot_checksum(out, HEADER_SEED));
}

/* What the sector at `offset` is; `seq` is set for SECTOR_OURS. */
static sector_t read_header(const hist_ring_t *ring, uint32_t offset, uint32_t *seq)
{
    uint8_t h[HIST_RECORD_SIZE];
    if (!flash_read(ring, offset, h)) {
        return SECTOR_IO;
    }
    if (memcmp(h, MAGIC, sizeof(MAGIC)) != 0 ||
        get_u16(h + HIST_CRC_AT) != slot_checksum(h, HEADER_SEED)) {
        return SECTOR_FREE;
    }
    if (h[4] != HIST_LAYOUT || h[6] != HIST_RECORD_SIZE) {
        return SECTOR_FOREIGN;
    }
    *seq = get_u32(h + 8);
    /* A sector number says where in the ring it is: one that is elsewhere is not ours. */
    if (h[5] != ring->id || *seq == 0 || *seq > HIST_SEQ_MAX ||
        sector_offset(ring, *seq) != offset) {
        return SECTOR_FREE;
    }
    return SECTOR_OURS;
}

/* Sector `seq` is still there: its place has not been given to a later one. */
static bool holds(const hist_ring_t *ring, uint32_t seq)
{
    uint32_t found;
    return read_header(ring, sector_offset(ring, seq), &found) == SECTOR_OURS && found == seq;
}

hist_ring_status_t hist_ring_open(hist_ring_t *ring, const hist_flash_t *flash, uint32_t base,
                                  uint8_t sectors, uint8_t id)
{
    *ring = (hist_ring_t){
        .flash = *flash, .base = base, .sectors = sectors, .id = id, .slot = SLOT_FULL
    };
    for (uint32_t i = 0; i < sectors; i++) {
        uint32_t seq;
        sector_t kind = read_header(ring, base + i * HIST_SECTOR_SIZE, &seq);
        if (kind == SECTOR_IO || kind == SECTOR_FOREIGN) {
            ring->status = kind == SECTOR_IO ? HIST_RING_IO : HIST_RING_FOREIGN;
            return ring->status;
        }
        if (kind == SECTOR_OURS && seq > ring->seq) {
            ring->seq = seq;
        }
    }
    if (ring->seq == 0) {
        return HIST_RING_OK; /* nothing yet: the first record starts sector 1 */
    }
    /* On after the last slot that was touched: one a power cut left half written
     * is never written again. */
    unsigned slot = HIST_RECORDS_PER_SECTOR;
    for (; slot >= 1; slot--) {
        uint8_t bytes[HIST_RECORD_SIZE];
        if (!flash_read(ring, slot_offset(ring, ring->seq, slot), bytes)) {
            ring->status = HIST_RING_IO;
            return ring->status;
        }
        if (!slot_is_empty(bytes)) {
            break;
        }
    }
    ring->slot = (uint8_t)(slot + 1);
    return HIST_RING_OK;
}

/* Wipes and erases the next sector and gives it its header. Until that is on flash
 * the ring stands where it stood: a power cut, or a header that didn't stick, is
 * made up for by doing it again. */
static bool start_sector(hist_ring_t *ring)
{
    if (ring->seq >= HIST_SEQ_MAX) {
        return false;
    }
    uint32_t seq = ring->seq + 1;
    uint32_t offset = sector_offset(ring, seq);
    uint8_t header[HIST_RECORD_SIZE];
    pack_header(ring, seq, header);
    /* The old header goes first: whatever a cut erase leaves of the sector, it is no
     * sector of the ring any more. */
    static const uint8_t WIPED[HIST_RECORD_SIZE] = { 0 };
    if (!ring->flash.write(ring->flash.ctx, offset, WIPED, sizeof(WIPED)) ||
        !ring->flash.erase(ring->flash.ctx, offset) || !flash_write(ring, offset, header)) {
        return false;
    }
    ring->seq = seq;
    ring->slot = 1;
    return true;
}

bool hist_ring_append(hist_ring_t *ring, const hist_record_t *record)
{
    if (ring->status != HIST_RING_OK) {
        return false;
    }
    uint8_t bytes[HIST_RECORD_SIZE];
    hist_record_pack(record, bytes);
    for (int tries = 0; tries < HIST_WRITE_TRIES; tries++) {
        if (ring->slot > HIST_RECORDS_PER_SECTOR && !start_sector(ring)) {
            return false;
        }
        uint32_t offset = slot_offset(ring, ring->seq, ring->slot);
        ring->slot++; /* written or spoilt: this slot has had its turn */
        if (flash_write(ring, offset, bytes)) {
            return true;
        }
    }
    return false;
}

/* The oldest sector the ring can still hold. */
static uint32_t oldest_seq(const hist_ring_t *ring)
{
    return ring->seq > ring->sectors ? ring->seq - ring->sectors + 1 : 1;
}

hist_cursor_t hist_ring_cursor(const hist_ring_t *ring, uint32_t slots)
{
    if (ring->status != HIST_RING_OK || ring->seq == 0) {
        return (hist_cursor_t){ 0 };
    }
    uint64_t write_at = (uint64_t)(ring->seq - 1) * HIST_RECORDS_PER_SECTOR + ring->slot - 1;
    uint64_t oldest = (uint64_t)(oldest_seq(ring) - 1) * HIST_RECORDS_PER_SECTOR;
    uint64_t start = write_at > slots ? write_at - slots : 0;
    if (start < oldest) {
        start = oldest;
    }
    return (hist_cursor_t){ .seq = (uint32_t)(start / HIST_RECORDS_PER_SECTOR) + 1,
                            .slot = (uint8_t)(start % HIST_RECORDS_PER_SECTOR + 1) };
}

size_t hist_ring_read(const hist_ring_t *ring, hist_cursor_t *cursor, hist_record_t *out,
                      size_t max)
{
    if (ring->status != HIST_RING_OK || ring->seq == 0) {
        return 0;
    }
    size_t n = 0;
    uint32_t checked = 0; /* the sector whose header was looked at in this call */
    while (n < max) {
        if (cursor->seq < oldest_seq(ring)) {
            *cursor = (hist_cursor_t){ oldest_seq(ring), 1 };
        }
        if (cursor->slot > HIST_RECORDS_PER_SECTOR) {
            *cursor = (hist_cursor_t){ cursor->seq + 1, 1 };
        }
        if (cursor->seq > ring->seq || (cursor->seq == ring->seq && cursor->slot >= ring->slot)) {
            break;
        }
        if (checked != cursor->seq && !holds(ring, cursor->seq)) {
            *cursor = (hist_cursor_t){ cursor->seq + 1, 1 };
            continue;
        }
        checked = cursor->seq;
        /* The slots that are wanted, as far as this sector has them, in one read:
         * each read keeps every task waiting for a moment. */
        uint8_t bytes[READ_RUN * HIST_RECORD_SIZE];
        size_t last = cursor->seq == ring->seq ? ring->slot - 1u : HIST_RECORDS_PER_SECTOR;
        size_t run = last - cursor->slot + 1u;
        run = run > max - n ? max - n : run;
        run = run > READ_RUN ? READ_RUN : run;
        bool read = ring->flash.read(ring->flash.ctx, slot_offset(ring, cursor->seq, cursor->slot),
                                     bytes, run * HIST_RECORD_SIZE);
        for (size_t i = 0; read && i < run; i++) {
            if (hist_record_unpack(&bytes[i * HIST_RECORD_SIZE], &out[n]) == HIST_SLOT_RECORD) {
                n++;
            }
        }
        cursor->slot = (uint8_t)(cursor->slot + run);
    }
    return n;
}

bool hist_ring_newest(const hist_ring_t *ring, hist_record_t *out)
{
    if (ring->status != HIST_RING_OK) {
        return false;
    }
    unsigned slot = ring->slot;
    for (uint32_t seq = ring->seq; seq >= 1 && seq >= oldest_seq(ring); seq--) {
        if (holds(ring, seq)) {
            while (--slot >= 1) {
                uint8_t bytes[HIST_RECORD_SIZE];
                if (flash_read(ring, slot_offset(ring, seq, slot), bytes) &&
                    hist_record_unpack(bytes, out) == HIST_SLOT_RECORD) {
                    return true;
                }
            }
        }
        slot = SLOT_FULL;
    }
    return false;
}
