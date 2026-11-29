#include <unity.h>

#include "ascii.h"

void setUp(void) {}
void tearDown(void) {}

void test_is_digit(void)
{
    TEST_ASSERT_TRUE(ascii_is_digit('0'));
    TEST_ASSERT_TRUE(ascii_is_digit('9'));
    TEST_ASSERT_FALSE(ascii_is_digit('/'));
    TEST_ASSERT_FALSE(ascii_is_digit(':'));
}

void test_lower(void)
{
    TEST_ASSERT_EQUAL_UINT8('a', ascii_lower('A'));
    TEST_ASSERT_EQUAL_UINT8('z', ascii_lower('Z'));
    TEST_ASSERT_EQUAL_UINT8('a', ascii_lower('a'));
    TEST_ASSERT_EQUAL_UINT8('@', ascii_lower('@'));
    TEST_ASSERT_EQUAL_UINT8('[', ascii_lower('['));
    TEST_ASSERT_EQUAL_UINT8(0xC9, ascii_lower(0xC9));
}

void test_hex_value(void)
{
    TEST_ASSERT_EQUAL_INT(0, ascii_hex_value('0'));
    TEST_ASSERT_EQUAL_INT(9, ascii_hex_value('9'));
    TEST_ASSERT_EQUAL_INT(10, ascii_hex_value('a'));
    TEST_ASSERT_EQUAL_INT(15, ascii_hex_value('F'));
    TEST_ASSERT_EQUAL_INT(-1, ascii_hex_value('g'));
    TEST_ASSERT_EQUAL_INT(-1, ascii_hex_value('/'));
    TEST_ASSERT_EQUAL_INT(-1, ascii_hex_value(0xFF));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_is_digit);
    RUN_TEST(test_lower);
    RUN_TEST(test_hex_value);
    return UNITY_END();
}
