#include <string.h>
#include <unity.h>

#include "setup_json.h"

void setUp(void) {}
void tearDown(void) {}

static setup_network_t list[SETUP_SCAN_LIST_MAX];
static size_t count;
static char json[SETUP_JSON_MAX];

static void add(const char *ssid, int8_t rssi, bool secure)
{
    setup_networks_add(list, &count, ssid, strlen(ssid), rssi, secure);
}

void test_json_empty(void)
{
    size_t n = setup_json(SETUP_REASON_NONE, NULL, NULL, 0, false, json, sizeof(json));
    TEST_ASSERT_EQUAL_STRING(
        "{\"reason\":\"none\",\"reason_ssid\":\"\",\"scanning\":false,\"networks\":[]}", json);
    TEST_ASSERT_EQUAL_size_t(strlen(json), n);
}

void test_json_reason_and_nets(void)
{
    count = 0;
    add("Home", -60, true);
    add("Cafe", -80, false);
    setup_json(SETUP_REASON_AUTH, "Home", list, count, false, json, sizeof(json));
    TEST_ASSERT_EQUAL_STRING(
        "{\"reason\":\"auth\",\"reason_ssid\":\"Home\",\"scanning\":false,\"networks\":["
        "{\"ssid\":\"Home\",\"rssi\":-60,\"secure\":true},"
        "{\"ssid\":\"Cafe\",\"rssi\":-80,\"secure\":false}]}",
        json);
}

void test_json_no_connect_reason(void)
{
    setup_json(SETUP_REASON_NO_CONNECT, "Gone", NULL, 0, false, json, sizeof(json));
    TEST_ASSERT_EQUAL_STRING(
        "{\"reason\":\"no_connect\",\"reason_ssid\":\"Gone\",\"scanning\":false,\"networks\":[]}",
        json);
}

void test_json_scanning(void)
{
    setup_json(SETUP_REASON_NONE, NULL, NULL, 0, true, json, sizeof(json));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"scanning\":true"));
}

void test_json_escapes_ssid(void)
{
    count = 0;
    add("a\"b", -60, true);
    setup_json(SETUP_REASON_NONE, NULL, list, count, false, json, sizeof(json));
    TEST_ASSERT_NOT_NULL(strstr(json, "\"ssid\":\"a\\\"b\""));
}

void test_json_worst_case_fits(void)
{
    static setup_network_t worst[SETUP_SCAN_LIST_MAX];
    char ssid[WIFI_SSID_MAX_LEN + 1];
    memset(ssid, 0x01, WIFI_SSID_MAX_LEN);
    ssid[WIFI_SSID_MAX_LEN] = '\0';
    for (int i = 0; i < SETUP_SCAN_LIST_MAX; i++) {
        memcpy(worst[i].ssid, ssid, sizeof(ssid));
        worst[i].rssi = -128;
        worst[i].secure = false;
    }
    size_t n = setup_json(SETUP_REASON_NO_CONNECT, ssid, worst, SETUP_SCAN_LIST_MAX, false, json,
                          sizeof(json));
    TEST_ASSERT_TRUE(n > 0 && n < SETUP_JSON_MAX);
}

void test_json_too_small(void)
{
    char small[16] = "x";
    TEST_ASSERT_EQUAL_size_t(
        0, setup_json(SETUP_REASON_NONE, NULL, NULL, 0, false, small, sizeof(small)));
    TEST_ASSERT_EQUAL_CHAR('\0', small[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_json_empty);
    RUN_TEST(test_json_reason_and_nets);
    RUN_TEST(test_json_no_connect_reason);
    RUN_TEST(test_json_scanning);
    RUN_TEST(test_json_escapes_ssid);
    RUN_TEST(test_json_worst_case_fits);
    RUN_TEST(test_json_too_small);
    return UNITY_END();
}
