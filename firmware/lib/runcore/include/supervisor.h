#pragma once

/*
 * When normal mode restarts the device by itself: WiFi that stays away, a
 * network that says "connected" but passes nothing, memory that is running out.
 * Plain C, no ESP-IDF dependencies, unit-tested. (Giving up on a network that
 * was never reached is recovery.h.)
 */

#include <stdbool.h>
#include <stddef.h>

#define SUPERVISOR_OFFLINE_RESTART_S   (15 * 60)
#define SUPERVISOR_NO_CLIENT_RESTART_S (30 * 60)   /* online, clients seen before, nobody now */
#define SUPERVISOR_MIN_HEAP_BLOCK      (16 * 1024) /* largest free block below this: restart */

typedef enum {
    SUPERVISOR_OK,
    SUPERVISOR_RESTART_OFFLINE,
    SUPERVISOR_RESTART_NO_CLIENTS,
    SUPERVISOR_RESTART_HEAP,
} supervisor_verdict_t;

/* What is remembered between steps; starts as all zeros. */
typedef struct {
    unsigned offline_s;   /* without WiFi */
    unsigned no_client_s; /* online without a client, after there was one */
    bool had_client;
} supervisor_t;

typedef struct {
    bool wifi_connected;
    unsigned clients;          /* connected on the telegram port */
    bool page_served;          /* the status page was asked for since the last step */
    size_t largest_free_block; /* of the heap, in bytes */
} supervisor_input_t;

/* One look at the device, `period_s` after the last. "Connected" can hide a
 * network that passes no traffic (a mesh node without backhaul): clients that
 * were here and stay away reveal it, unless someone is looking at the status
 * page, which shows that traffic does pass. */
supervisor_verdict_t supervisor_step(supervisor_t *s, const supervisor_input_t *in,
                                     unsigned period_s);
