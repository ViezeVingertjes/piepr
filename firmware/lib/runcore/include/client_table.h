#pragma once

/*
 * Who has a place on the telegram port: a fixed number of slots, the oldest
 * client making room when all are taken. Only the bookkeeping; the sockets and
 * the lock around this table are the TCP server's (src/net/tcp_server.c). Plain
 * C, no ESP-IDF dependencies, no heap, unit-tested.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int fd;              /* -1 = free */
    bool send_failed;    /* a send could not be completed; the owner closes it */
    int send_result;     /* bytes of that send, or -errno */
    bool half_closed;    /* the client sent FIN: keep sending, stop reading */
    uint32_t accept_seq; /* order of arrival; the lowest is the oldest */
} client_slot_t;

typedef struct {
    client_slot_t *slots; /* the caller's array */
    size_t count;
    uint32_t next_seq;
} client_table_t;

/* All `count` slots free. */
void client_table_init(client_table_t *t, client_slot_t *slots, size_t count);

/* A free slot, or -1 when every slot is taken. */
int client_table_free_slot(const client_table_t *t);

/* The taken slot that was filled longest ago, or -1 when none is taken. */
int client_table_oldest(const client_table_t *t);

/* Fills `slot` with a client that arrived now. */
void client_table_put(client_table_t *t, int slot, int fd);

/* Frees `slot`. */
void client_table_clear(client_table_t *t, int slot);

/* Notes that a send to `slot` gave `result`; the slot stays taken until cleared. */
void client_table_mark_failed(client_table_t *t, int slot, int result);

/* How many clients still receive telegrams: taken and not failed. */
size_t client_table_active(const client_table_t *t);
