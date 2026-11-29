#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "setup_survey.h"

void setUp(void) {}
void tearDown(void) {}

static setup_network_t list[SETUP_NETWORKS_MAX];
static size_t count;

static const char *net_name(int i)
{
    static char ssid[8];
    snprintf(ssid, sizeof(ssid), "net%d", i);
    return ssid;
}

#define SURVEY_MAX 4
static setup_survey_entry_t survey[SURVEY_MAX];
static size_t surveyed;

static void reading(uint8_t scan, const char *ssid, int8_t rssi)
{
    setup_survey_add(survey, &surveyed, SURVEY_MAX, scan, ssid, strlen(ssid), rssi, true);
}

static void survey_result(void)
{
    count = 0;
    setup_survey_result(survey, surveyed, list, &count);
}

void test_survey_averages_over_scans(void)
{
    surveyed = 0;
    reading(0, "a", -50);
    reading(1, "a", -70);
    reading(2, "a", -60);
    survey_result();
    TEST_ASSERT_EQUAL_size_t(1, count);
    TEST_ASSERT_EQUAL_INT8(-60, list[0].rssi);
}

void test_survey_momentary_dip_keeps_rank(void)
{
    surveyed = 0;
    reading(0, "usual", -50);
    reading(0, "steady", -60);
    reading(1, "usual", -75); /* one bad moment */
    reading(1, "steady", -60);
    reading(2, "usual", -50);
    reading(2, "steady", -60);
    survey_result();
    TEST_ASSERT_EQUAL_STRING("usual", list[0].ssid);
    TEST_ASSERT_EQUAL_STRING("steady", list[1].ssid);
}

void test_survey_counts_strongest_per_scan(void)
{
    surveyed = 0;
    reading(0, "mesh", -70);
    reading(0, "mesh", -50); /* second access point, same scan */
    reading(1, "mesh", -50);
    survey_result();
    TEST_ASSERT_EQUAL_UINT8(2, survey[0].scans);
    TEST_ASSERT_EQUAL_INT8(-50, list[0].rssi);
}

void test_survey_averages_only_scans_that_saw_it(void)
{
    surveyed = 0;
    reading(0, "a", -60);
    reading(2, "a", -70);
    survey_result();
    TEST_ASSERT_EQUAL_INT8(-65, list[0].rssi);
}

void test_survey_full_still_counts_known_names(void)
{
    surveyed = 0;
    for (int i = 0; i < SURVEY_MAX; i++) {
        reading(0, net_name(i), -50);
    }
    reading(1, net_name(0), -50);
    TEST_ASSERT_EQUAL_UINT8(2, survey[0].scans);
}

void test_survey_full_replaces_weakest(void)
{
    surveyed = 0;
    for (int i = 0; i < SURVEY_MAX; i++) {
        reading(0, net_name(i), (int8_t)(-60 - i)); /* last one weakest */
    }
    reading(0, "home", -45);
    TEST_ASSERT_EQUAL_size_t(SURVEY_MAX, surveyed);
    survey_result();
    TEST_ASSERT_EQUAL_STRING("home", list[0].ssid);
    for (size_t i = 0; i < count; i++) {
        TEST_ASSERT_NOT_EQUAL(0, strcmp(net_name(SURVEY_MAX - 1), list[i].ssid));
    }
}

void test_survey_full_drops_weaker_new_name(void)
{
    surveyed = 0;
    for (int i = 0; i < SURVEY_MAX; i++) {
        reading(0, net_name(i), -60);
    }
    reading(0, "far", -75);
    survey_result();
    for (size_t i = 0; i < count; i++) {
        TEST_ASSERT_NOT_EQUAL(0, strcmp("far", list[i].ssid));
    }
}

void test_survey_secure_if_any_access_point_is(void)
{
    surveyed = 0;
    setup_survey_add(survey, &surveyed, SURVEY_MAX, 0, "Home", 4, -80, false);
    setup_survey_add(survey, &surveyed, SURVEY_MAX, 0, "Home", 4, -50, true);
    survey_result();
    TEST_ASSERT_TRUE(list[0].secure);
}

void test_survey_average_rounds_down(void)
{
    surveyed = 0;
    reading(0, "edge", SETUP_NETWORKS_MIN_RSSI);
    reading(1, "edge", SETUP_NETWORKS_MIN_RSSI - 1); /* mean is half a dB below the limit */
    survey_result();
    TEST_ASSERT_EQUAL_size_t(0, count);
}

void test_survey_ignores_invalid_names(void)
{
    char longname[WIFI_SSID_MAX_LEN + 1];
    memset(longname, 'x', sizeof(longname));
    surveyed = 0;
    setup_survey_add(survey, &surveyed, SURVEY_MAX, 0, "", 0, -50, true);
    setup_survey_add(survey, &surveyed, SURVEY_MAX, 0, longname, sizeof(longname), -50, true);
    TEST_ASSERT_EQUAL_size_t(0, surveyed);
}

void test_survey_min_rssi_applies_to_average(void)
{
    surveyed = 0;
    reading(0, "flaky", SETUP_NETWORKS_MIN_RSSI + 5);
    reading(1, "flaky", SETUP_NETWORKS_MIN_RSSI - 15);
    survey_result();
    TEST_ASSERT_EQUAL_size_t(0, count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_survey_averages_over_scans);
    RUN_TEST(test_survey_momentary_dip_keeps_rank);
    RUN_TEST(test_survey_counts_strongest_per_scan);
    RUN_TEST(test_survey_averages_only_scans_that_saw_it);
    RUN_TEST(test_survey_full_still_counts_known_names);
    RUN_TEST(test_survey_full_replaces_weakest);
    RUN_TEST(test_survey_full_drops_weaker_new_name);
    RUN_TEST(test_survey_secure_if_any_access_point_is);
    RUN_TEST(test_survey_average_rounds_down);
    RUN_TEST(test_survey_ignores_invalid_names);
    RUN_TEST(test_survey_min_rssi_applies_to_average);
    return UNITY_END();
}
