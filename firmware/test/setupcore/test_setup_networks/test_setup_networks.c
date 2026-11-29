#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "setup_networks.h"

void setUp(void) {}
void tearDown(void) {}

static setup_network_t list[SETUP_NETWORKS_MAX];
static size_t count;

static void add(const char *ssid, int8_t rssi, bool secure)
{
    setup_networks_add(list, &count, ssid, strlen(ssid), rssi, secure);
}

static const char *net_name(int i)
{
    static char ssid[8];
    snprintf(ssid, sizeof(ssid), "net%d", i);
    return ssid;
}

/* net0 strongest down to the weakest, last entry. */
static void fill_list(void)
{
    count = 0;
    for (int i = 0; i < SETUP_NETWORKS_MAX; i++) {
        add(net_name(i), (int8_t)(-40 - i), true);
    }
}

void test_add_sorted(void)
{
    count = 0;
    add("a", -70, true);
    add("b", -50, true);
    add("c", -60, true);
    TEST_ASSERT_EQUAL_size_t(3, count);
    TEST_ASSERT_EQUAL_STRING("b", list[0].ssid);
    TEST_ASSERT_EQUAL_STRING("c", list[1].ssid);
    TEST_ASSERT_EQUAL_STRING("a", list[2].ssid);
}

void test_add_merges_duplicate_keeps_strongest(void)
{
    count = 0;
    add("Mesh", -70, false);
    add("Mesh", -40, true);
    TEST_ASSERT_EQUAL_size_t(1, count);
    TEST_ASSERT_EQUAL_INT8(-40, list[0].rssi);
    TEST_ASSERT_TRUE(list[0].secure);
}

void test_add_ignores_weaker_duplicate(void)
{
    count = 0;
    add("Mesh", -40, true);
    add("x", -50, true);
    add("Mesh", -70, false);
    TEST_ASSERT_EQUAL_size_t(2, count);
    TEST_ASSERT_EQUAL_STRING("Mesh", list[0].ssid);
    TEST_ASSERT_EQUAL_INT8(-40, list[0].rssi);
    TEST_ASSERT_TRUE(list[0].secure);
}

void test_add_ignores_hidden(void)
{
    count = 0;
    setup_networks_add(list, &count, "", 0, -40, true);
    TEST_ASSERT_EQUAL_size_t(0, count);
}

void test_add_min_rssi_boundary(void)
{
    count = 0;
    add("weak", SETUP_NETWORKS_MIN_RSSI - 1, true);
    add("edge", SETUP_NETWORKS_MIN_RSSI, true);
    TEST_ASSERT_EQUAL_size_t(1, count);
    TEST_ASSERT_EQUAL_STRING("edge", list[0].ssid);
}

void test_add_ignores_too_long(void)
{
    count = 0;
    setup_networks_add(list, &count, "123456789012345678901234567890123", 33, -40, true);
    TEST_ASSERT_EQUAL_size_t(0, count);
}

void test_add_ignores_invalid_utf8(void)
{
    /* A Latin-1 name can't be shown or posted back unchanged by the page. */
    count = 0;
    setup_networks_add(list, &count, "Caf\xE9", 4, -40, true);
    TEST_ASSERT_EQUAL_size_t(0, count);
}

void test_add_accepts_max_len_unterminated(void)
{
    char ssid[32];
    memset(ssid, 'x', sizeof(ssid));
    count = 0;
    setup_networks_add(list, &count, ssid, sizeof(ssid), -40, true);
    TEST_ASSERT_EQUAL_size_t(1, count);
    TEST_ASSERT_EQUAL_size_t(32, strlen(list[0].ssid));
}

void test_add_full_evicts_weakest(void)
{
    fill_list();
    add("strong", -30, true);
    TEST_ASSERT_EQUAL_size_t(SETUP_NETWORKS_MAX, count);
    TEST_ASSERT_EQUAL_STRING("strong", list[0].ssid);
    TEST_ASSERT_EQUAL_STRING(net_name(SETUP_NETWORKS_MAX - 2), list[SETUP_NETWORKS_MAX - 1].ssid);
}

void test_add_full_drops_weaker(void)
{
    fill_list();
    add("weak", -90, true);
    TEST_ASSERT_EQUAL_size_t(SETUP_NETWORKS_MAX, count);
    TEST_ASSERT_EQUAL_STRING(net_name(SETUP_NETWORKS_MAX - 1), list[SETUP_NETWORKS_MAX - 1].ssid);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_add_sorted);
    RUN_TEST(test_add_merges_duplicate_keeps_strongest);
    RUN_TEST(test_add_ignores_weaker_duplicate);
    RUN_TEST(test_add_ignores_hidden);
    RUN_TEST(test_add_min_rssi_boundary);
    RUN_TEST(test_add_ignores_too_long);
    RUN_TEST(test_add_ignores_invalid_utf8);
    RUN_TEST(test_add_accepts_max_len_unterminated);
    RUN_TEST(test_add_full_evicts_weakest);
    RUN_TEST(test_add_full_drops_weaker);
    return UNITY_END();
}
