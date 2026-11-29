#include <unity.h>

#include "supervisor.h"

#define PERIOD_S 5
#define HEALTHY  (64 * 1024)

static supervisor_t s;

void setUp(void)
{
    s = (supervisor_t){ 0 };
}
void tearDown(void) {}

static supervisor_verdict_t step(bool wifi_connected, unsigned clients)
{
    const supervisor_input_t in = { .wifi_connected = wifi_connected,
                                    .clients = clients,
                                    .largest_free_block = HEALTHY };
    return supervisor_step(&s, &in, PERIOD_S);
}

/* `steps` steps that must all be fine. */
static void fine_for(int steps, bool wifi_connected, unsigned clients)
{
    for (int i = 0; i < steps; i++) {
        TEST_ASSERT_EQUAL_INT(SUPERVISOR_OK, step(wifi_connected, clients));
    }
}

void test_online_with_clients_is_fine(void)
{
    fine_for(1000, true, 2);
}

void test_offline_restarts_after_15_minutes(void)
{
    fine_for(SUPERVISOR_OFFLINE_RESTART_S / PERIOD_S - 1, false, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_OFFLINE, step(false, 0));
}

void test_coming_back_online_starts_the_count_again(void)
{
    fine_for(SUPERVISOR_OFFLINE_RESTART_S / PERIOD_S - 1, false, 0);
    fine_for(1, true, 0);
    fine_for(SUPERVISOR_OFFLINE_RESTART_S / PERIOD_S - 1, false, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_OFFLINE, step(false, 0));
}

void test_without_a_client_ever_it_never_restarts(void)
{
    fine_for(1000, true, 0);
}

void test_clients_gone_for_30_minutes_restarts(void)
{
    fine_for(1, true, 1);
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_NO_CLIENTS, step(true, 0));
}

void test_a_client_coming_back_starts_the_count_again(void)
{
    fine_for(1, true, 1);
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    fine_for(1, true, 1);
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_NO_CLIENTS, step(true, 0));
}

void test_time_offline_does_not_count_as_no_clients(void)
{
    fine_for(1, true, 1);
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    fine_for(1, false, 0);
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_NO_CLIENTS, step(true, 0));
}

/* One step in which the status page was asked for, online without clients. */
static supervisor_verdict_t step_with_page(void)
{
    const supervisor_input_t in = { .wifi_connected = true,
                                    .page_served = true,
                                    .largest_free_block = HEALTHY };
    return supervisor_step(&s, &in, PERIOD_S);
}

void test_a_served_page_starts_the_no_client_count_again(void)
{
    fine_for(1, true, 1);
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_OK, step_with_page());
    fine_for(SUPERVISOR_NO_CLIENT_RESTART_S / PERIOD_S - 1, true, 0);
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_NO_CLIENTS, step(true, 0));
}

void test_a_page_in_use_keeps_it_running(void)
{
    fine_for(1, true, 1);
    for (int i = 0; i < 1000; i++) {
        TEST_ASSERT_EQUAL_INT(SUPERVISOR_OK, step_with_page());
    }
}

void test_a_served_page_does_not_hide_being_offline(void)
{
    const supervisor_input_t in = { .wifi_connected = false,
                                    .page_served = true,
                                    .largest_free_block = HEALTHY };
    for (int i = 0; i < SUPERVISOR_OFFLINE_RESTART_S / PERIOD_S - 1; i++) {
        TEST_ASSERT_EQUAL_INT(SUPERVISOR_OK, supervisor_step(&s, &in, PERIOD_S));
    }
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_OFFLINE, supervisor_step(&s, &in, PERIOD_S));
}

void test_a_small_heap_restarts(void)
{
    supervisor_input_t in = { .wifi_connected = true,
                              .largest_free_block = SUPERVISOR_MIN_HEAP_BLOCK };
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_OK, supervisor_step(&s, &in, PERIOD_S));
    in.largest_free_block--;
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_HEAP, supervisor_step(&s, &in, PERIOD_S));
}

void test_offline_is_reported_before_a_small_heap(void)
{
    const supervisor_input_t in = { .wifi_connected = false, .largest_free_block = 0 };
    for (int i = 0; i < SUPERVISOR_OFFLINE_RESTART_S / PERIOD_S - 1; i++) {
        TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_HEAP, supervisor_step(&s, &in, PERIOD_S));
    }
    TEST_ASSERT_EQUAL_INT(SUPERVISOR_RESTART_OFFLINE, supervisor_step(&s, &in, PERIOD_S));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_online_with_clients_is_fine);
    RUN_TEST(test_offline_restarts_after_15_minutes);
    RUN_TEST(test_coming_back_online_starts_the_count_again);
    RUN_TEST(test_without_a_client_ever_it_never_restarts);
    RUN_TEST(test_clients_gone_for_30_minutes_restarts);
    RUN_TEST(test_a_client_coming_back_starts_the_count_again);
    RUN_TEST(test_time_offline_does_not_count_as_no_clients);
    RUN_TEST(test_a_served_page_starts_the_no_client_count_again);
    RUN_TEST(test_a_page_in_use_keeps_it_running);
    RUN_TEST(test_a_served_page_does_not_hide_being_offline);
    RUN_TEST(test_a_small_heap_restarts);
    RUN_TEST(test_offline_is_reported_before_a_small_heap);
    return UNITY_END();
}
