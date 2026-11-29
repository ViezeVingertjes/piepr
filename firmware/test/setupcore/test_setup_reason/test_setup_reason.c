#include <unity.h>

#include "setup_reason.h"

void setUp(void) {}
void tearDown(void) {}

void test_each_reason_has_its_name(void)
{
    TEST_ASSERT_EQUAL_STRING("none", setup_reason_name(SETUP_REASON_NONE));
    TEST_ASSERT_EQUAL_STRING("no_connect", setup_reason_name(SETUP_REASON_NO_CONNECT));
    TEST_ASSERT_EQUAL_STRING("auth", setup_reason_name(SETUP_REASON_AUTH));
}

void test_anything_else_is_none(void)
{
    TEST_ASSERT_EQUAL_STRING("none", setup_reason_name((setup_reason_t)99));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_each_reason_has_its_name);
    RUN_TEST(test_anything_else_is_none);
    return UNITY_END();
}
