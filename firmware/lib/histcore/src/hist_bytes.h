#pragma once

/*
 * How a slot of the history is laid out in bytes, for the records and for the
 * headers of the ring's sectors: numbers with the low byte first, a checksum in
 * the last two bytes, and all ones for a slot that was never written.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "crc16.h"
#include "hist_record.h"

#define HIST_CRC_AT (HIST_RECORD_SIZE - 2)

static inline void put_u16(uint8_t *at, uint32_t v)
{
    at[0] = (uint8_t)v;
    at[1] = (uint8_t)(v >> 8);
}

static inline void put_u32(uint8_t *at, uint32_t v)
{
    put_u16(at, v);
    put_u16(at + 2, v >> 16);
}

static inline uint32_t get_u16(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8;
}

static inline uint32_t get_u32(const uint8_t *at)
{
    return get_u16(at) | get_u16(at + 2) << 16;
}

/* The checksum a slot should carry. Each kind of slot has a `seed` of its own,
 * so that one is never taken for the other, nor a slot of all zeros for either. */
static inline uint32_t slot_checksum(const uint8_t slot[HIST_RECORD_SIZE], uint32_t seed)
{
    return crc16_arc(slot, HIST_CRC_AT) ^ seed;
}

static inline bool slot_is_empty(const uint8_t slot[HIST_RECORD_SIZE])
{
    for (size_t i = 0; i < HIST_RECORD_SIZE; i++) {
        if (slot[i] != 0xFF) {
            return false;
        }
    }
    return true;
}
