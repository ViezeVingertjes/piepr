#include "client_table.h"

void client_table_init(client_table_t *t, client_slot_t *slots, size_t count)
{
    *t = (client_table_t){ .slots = slots, .count = count };
    for (size_t i = 0; i < count; i++) {
        client_table_clear(t, (int)i);
    }
}

int client_table_free_slot(const client_table_t *t)
{
    for (size_t i = 0; i < t->count; i++) {
        if (t->slots[i].fd < 0) {
            return (int)i;
        }
    }
    return -1;
}

/* Unsigned subtraction keeps the order right when next_seq wraps around. */
int client_table_oldest(const client_table_t *t)
{
    int oldest = -1;
    for (size_t i = 0; i < t->count; i++) {
        if (t->slots[i].fd >= 0 &&
            (oldest < 0 || (int32_t)(t->slots[i].accept_seq - t->slots[oldest].accept_seq) < 0)) {
            oldest = (int)i;
        }
    }
    return oldest;
}

void client_table_put(client_table_t *t, int slot, int fd)
{
    t->slots[slot] = (client_slot_t){ .fd = fd, .accept_seq = t->next_seq++ };
}

void client_table_clear(client_table_t *t, int slot)
{
    t->slots[slot] = (client_slot_t){ .fd = -1 };
}

void client_table_mark_failed(client_table_t *t, int slot, int result)
{
    t->slots[slot].send_failed = true;
    t->slots[slot].send_result = result;
}

size_t client_table_active(const client_table_t *t)
{
    size_t active = 0;
    for (size_t i = 0; i < t->count; i++) {
        active += t->slots[i].fd >= 0 && !t->slots[i].send_failed;
    }
    return active;
}
