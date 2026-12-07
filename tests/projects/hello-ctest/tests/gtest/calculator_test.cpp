#include "calculator.h"

#include <gtest/gtest.h>

TEST(Calculator, Adds)
{
    EXPECT_EQ(calculator::add(2, 3), 5);
    EXPECT_EQ(calculator::add(-2, 2), 0);
}

TEST(Calculator, Divides)
{
    EXPECT_EQ(calculator::divide(10, 2), 5);
}

// Fails on purpose: Go to Failure, Run Failed Tests.
TEST(Calculator, DividesByZero)
{
    EXPECT_EQ(calculator::divide(1, 0), -1) << "dividing by zero should say so";
}

TEST(Calculator, DISABLED_Overflows)
{
    EXPECT_EQ(calculator::add(2147483647, 1), 0);
}

class Primes : public testing::TestWithParam<int>
{};

TEST_P(Primes, AreFound)
{
    EXPECT_TRUE(calculator::isPrime(GetParam()));
}

// 9 is not prime: one of the parameterized tests fails.
INSTANTIATE_TEST_SUITE_P(Small, Primes, testing::Values(2, 3, 5, 7, 9));

struct Counter : testing::Test {
    int count{0};
};

TEST_F(Counter, StartsAtZero)
{
    EXPECT_EQ(count, 0);
}

TEST_F(Counter, Skips)
{
    GTEST_SKIP() << "not ready yet";
}
