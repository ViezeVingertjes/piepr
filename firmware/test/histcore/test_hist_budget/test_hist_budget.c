#include <unity.h>

#include "hist_budget.h"

void setUp(void) {}
void tearDown(void) {}

static hist_budget_t s_b;

void test_room_for_two_at_the_start(void)
{
    hist_budget_init(&s_b, 900, 1000);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 1000));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 1000));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 1000));
}

void test_one_more_every_half_period(void)
{
    hist_budget_init(&s_b, 900, 0);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 0));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 0));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 449));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 450));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 450));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 899));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 900));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 1349));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 1350));
}

void test_never_more_than_two_saved_up(void)
{
    hist_budget_init(&s_b, 900, 0);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 100000));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 100000));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 100000));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 100449)); /* the wait starts when one is taken */
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 100450));
}

void test_the_wait_starts_at_the_first_one_taken(void)
{
    hist_budget_init(&s_b, 900, 0);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 1000)); /* one left; the next is due at 1450 */
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 1300));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 1449));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 1450));
}

void test_two_come_free_in_a_whole_period(void)
{
    hist_budget_init(&s_b, 900, 0);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 0));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 0));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 900));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 900));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 900));
}

void test_a_long_period(void)
{
    hist_budget_init(&s_b, 86400, 0);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 0));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 0));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, 43199));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, 43200));
}

void test_the_uptime_may_wrap(void)
{
    const uint32_t start = UINT32_MAX - 100;
    hist_budget_init(&s_b, 900, start);
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, start));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, start));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, start + 449)); /* 348 */
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, start + 450));
    TEST_ASSERT_FALSE(hist_budget_take(&s_b, start + 899));
    TEST_ASSERT_TRUE(hist_budget_take(&s_b, start + 900));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_room_for_two_at_the_start);
    RUN_TEST(test_one_more_every_half_period);
    RUN_TEST(test_never_more_than_two_saved_up);
    RUN_TEST(test_the_wait_starts_at_the_first_one_taken);
    RUN_TEST(test_two_come_free_in_a_whole_period);
    RUN_TEST(test_a_long_period);
    RUN_TEST(test_the_uptime_may_wrap);
    return UNITY_END();
}
