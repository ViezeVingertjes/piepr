#include <unity.h>

#include "utf8.h"

void setUp(void) {}
void tearDown(void) {}

void test_ascii_and_whole_sequences_are_valid(void)
{
    TEST_ASSERT_TRUE(utf8_valid("", 0));
    TEST_ASSERT_TRUE(utf8_valid("caf\xC3\xA9 \xF0\x9F\x93\xB6", 10));
}

void test_a_stray_byte_is_invalid(void)
{
    TEST_ASSERT_FALSE(utf8_valid("Caf\xE9", 4));
    TEST_ASSERT_FALSE(utf8_valid("\x80", 1));
}

void test_a_sequence_cut_short_is_invalid(void)
{
    TEST_ASSERT_FALSE(utf8_valid("a\xC3", 2));
    TEST_ASSERT_FALSE(utf8_valid("\xF0\x9F\x93", 3));
}

void test_overlong_surrogate_and_too_high_are_invalid(void)
{
    TEST_ASSERT_FALSE(utf8_valid("\xC0\xAF", 2));
    TEST_ASSERT_FALSE(utf8_valid("\xE0\x80\xAF", 3));
    TEST_ASSERT_FALSE(utf8_valid("\xED\xA0\x80", 3));
    TEST_ASSERT_FALSE(utf8_valid("\xF4\x90\x80\x80", 4));
}

void test_sequence_len(void)
{
    TEST_ASSERT_EQUAL_size_t(2, utf8_sequence_len((const uint8_t *)"\xC3\xA9", 2));
    TEST_ASSERT_EQUAL_size_t(3, utf8_sequence_len((const uint8_t *)"\xE2\x82\xAC", 3));
    TEST_ASSERT_EQUAL_size_t(4, utf8_sequence_len((const uint8_t *)"\xF0\x9F\x93\xB6", 4));
    TEST_ASSERT_EQUAL_size_t(0, utf8_sequence_len((const uint8_t *)"\xF0\x9F\x93\xB6", 3));
    TEST_ASSERT_EQUAL_size_t(1, utf8_sequence_len((const uint8_t *)"a", 1));
    TEST_ASSERT_EQUAL_size_t(0, utf8_sequence_len((const uint8_t *)"\xFF", 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ascii_and_whole_sequences_are_valid);
    RUN_TEST(test_a_stray_byte_is_invalid);
    RUN_TEST(test_a_sequence_cut_short_is_invalid);
    RUN_TEST(test_overlong_surrogate_and_too_high_are_invalid);
    RUN_TEST(test_sequence_len);
    return UNITY_END();
}
