#include <stdint.h>
#include <unity.h>

#include "client_table.h"

#define SLOTS 3

static client_slot_t slots[SLOTS];
static client_table_t table;

void setUp(void)
{
    client_table_init(&table, slots, SLOTS);
}
void tearDown(void) {}

static void fill(void)
{
    for (int i = 0; i < SLOTS; i++) {
        client_table_put(&table, client_table_free_slot(&table), 10 + i);
    }
}

void test_a_new_table_is_empty(void)
{
    TEST_ASSERT_EQUAL_INT(0, client_table_free_slot(&table));
    TEST_ASSERT_EQUAL_INT(-1, client_table_oldest(&table));
    TEST_ASSERT_EQUAL_size_t(0, client_table_active(&table));
    TEST_ASSERT_EQUAL_INT(-1, slots[SLOTS - 1].fd);
}

void test_put_fills_the_slots_in_order(void)
{
    fill();
    TEST_ASSERT_EQUAL_INT(10, slots[0].fd);
    TEST_ASSERT_EQUAL_INT(12, slots[2].fd);
    TEST_ASSERT_EQUAL_INT(-1, client_table_free_slot(&table));
    TEST_ASSERT_EQUAL_size_t(SLOTS, client_table_active(&table));
}

void test_the_oldest_is_the_first_one_put(void)
{
    fill();
    TEST_ASSERT_EQUAL_INT(0, client_table_oldest(&table));
    client_table_clear(&table, 0);
    client_table_put(&table, 0, 13);
    TEST_ASSERT_EQUAL_INT(1, client_table_oldest(&table));
}

void test_the_oldest_skips_free_slots(void)
{
    fill();
    client_table_clear(&table, 0);
    TEST_ASSERT_EQUAL_INT(1, client_table_oldest(&table));
}

void test_the_oldest_survives_the_counter_wrapping(void)
{
    table.next_seq = UINT32_MAX - 1;
    fill(); /* arrivals UINT32_MAX - 1, UINT32_MAX, 0 */
    TEST_ASSERT_EQUAL_INT(0, client_table_oldest(&table));
    client_table_clear(&table, 0);
    TEST_ASSERT_EQUAL_INT(1, client_table_oldest(&table));
}

void test_a_failed_slot_stays_taken_but_is_not_active(void)
{
    fill();
    client_table_mark_failed(&table, 1, -104);
    TEST_ASSERT_TRUE(slots[1].send_failed);
    TEST_ASSERT_EQUAL_INT(-104, slots[1].send_result);
    TEST_ASSERT_EQUAL_size_t(SLOTS - 1, client_table_active(&table));
    TEST_ASSERT_EQUAL_INT(-1, client_table_free_slot(&table));
}

void test_clear_resets_every_field(void)
{
    fill();
    client_table_mark_failed(&table, 1, 512);
    slots[1].half_closed = true;
    client_table_clear(&table, 1);
    TEST_ASSERT_EQUAL_INT(-1, slots[1].fd);
    TEST_ASSERT_FALSE(slots[1].send_failed);
    TEST_ASSERT_FALSE(slots[1].half_closed);
    TEST_ASSERT_EQUAL_INT(0, slots[1].send_result);
    TEST_ASSERT_EQUAL_INT(1, client_table_free_slot(&table));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_new_table_is_empty);
    RUN_TEST(test_put_fills_the_slots_in_order);
    RUN_TEST(test_the_oldest_is_the_first_one_put);
    RUN_TEST(test_the_oldest_skips_free_slots);
    RUN_TEST(test_the_oldest_survives_the_counter_wrapping);
    RUN_TEST(test_a_failed_slot_stays_taken_but_is_not_active);
    RUN_TEST(test_clear_resets_every_field);
    return UNITY_END();
}
