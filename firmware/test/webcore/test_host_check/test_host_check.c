#include <string.h>
#include <unity.h>

#include "host_check.h"

void setUp(void) {}
void tearDown(void) {}

static const struct {
    const char *host;
    bool allowed;
} CASES[] = {
    /* its names, in any case, with a port or a closing dot */
    { "piepr.local", true },
    { "PIEPR.Local", true },
    { "piepr.local:80", true },
    { "piepr.local.", true },
    { "piepr.local.:80", true },
    { "piepr", true },
    { "piepr:8080", true },
    /* the number mDNS adds when another device already has the name */
    { "piepr-2.local", true },
    { "piepr-2", true },
    { "PIEPR-13.local:80", true },
    { "piepr-.local", false },
    { "piepr-2x.local", false },
    { "piepr-x.local", false },
    { "piepr--2.local", false },
    { "piepr-2-3.local", false },
    { "piepr-2.lan", false },
    /* an address is nobody else's name */
    { "192.168.50.230", true },
    { "192.168.50.230:80", true },
    { "0.0.0.0", true },
    /* names a router gives, or anyone could register */
    { "piepr.fritz.box", false },
    { "piepr.lan", false },
    { "piepr.local.evil.example", false },
    { "evilpiepr.local", false },
    { "piepr.localx", false },
    { "piepr.loca", false },
    { "xpiepr", false },
    { "piep", false },
    /* not an address after all */
    { "1.2.3", false },
    { "1.2.3.4.5", false },
    { "1.2.3.4.evil.example", false },
    { "256.1.1.1", false },
    { "1.2.3.1234", false },
    { "1..2.3", false },
    { "[::1]", false },
    /* nothing, or not quite a port */
    { "", false },
    { ".", false },
    { ":80", false },
    { "piepr.local:", false },
    { "piepr.local:80x", false },
    { "piepr.local:123456", false },
    { "piepr.local..", false },
    { " piepr.local", false },
    { "piepr.local ", false },
};

void test_hosts(void)
{
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) {
        const char *host = CASES[i].host;
        TEST_ASSERT_EQUAL_MESSAGE(CASES[i].allowed, host_check_allowed(host, strlen(host), "piepr"),
                                  host);
    }
}

void test_a_nul_inside_is_refused(void)
{
    TEST_ASSERT_FALSE(host_check_allowed("piep\0.local", 11, "piepr"));
    TEST_ASSERT_FALSE(host_check_allowed("piepr\0", 6, "piepr"));
}

void test_only_the_given_bytes_are_read(void)
{
    TEST_ASSERT_TRUE(host_check_allowed("piepr.local.evil.example", 11, "piepr"));
    TEST_ASSERT_FALSE(host_check_allowed("piepr.local", 10, "piepr"));
}

void test_the_device_s_own_name_decides(void)
{
    TEST_ASSERT_TRUE(host_check_allowed("piepr-dev.local", 15, "piepr-dev"));
    TEST_ASSERT_TRUE(host_check_allowed("piepr-dev", 9, "Piepr-Dev"));
    TEST_ASSERT_FALSE(host_check_allowed("piepr.local", 11, "piepr-dev"));
    TEST_ASSERT_TRUE(host_check_allowed("piepr-dev-2.local", 17, "piepr-dev"));
    TEST_ASSERT_FALSE(host_check_allowed("piepr-2.local", 13, "piepr-dev"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hosts);
    RUN_TEST(test_a_nul_inside_is_refused);
    RUN_TEST(test_only_the_given_bytes_are_read);
    RUN_TEST(test_the_device_s_own_name_decides);
    return UNITY_END();
}
