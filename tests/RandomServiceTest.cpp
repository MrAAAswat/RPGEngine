#include "RandomService.hpp"

#include <gtest/gtest.h>

TEST(RandomServiceTest, TheSameSeedGivesTheSameNumbersEverywhere) {
    RandomService random(1);
    EXPECT_EQ(random.Below(1000), 845);   // the numbers the C++ standard fixes for std::mt19937
    EXPECT_EQ(random.Below(1000), 139);
    EXPECT_EQ(random.Below(1000), 124);
    random.Seed(1);
    EXPECT_EQ(random.Below(1000), 845);
    EXPECT_NE(RandomService(2).Below(1000), 845);
}

TEST(RandomServiceTest, NumbersStayInRange) {
    RandomService random(7);
    int seen[4] = {};
    for (int i = 0; i < 1000; ++i) {
        const int n = random.Below(4);
        ASSERT_TRUE(n >= 0 && n < 4);
        ++seen[n];
        const float u = random.Unit();
        ASSERT_TRUE(u >= 0.0f && u < 1.0f) << u;
    }
    for (int n : seen) EXPECT_GT(n, 150);
    EXPECT_EQ(random.Below(0), 0);
    EXPECT_EQ(random.Below(-3), 0);
}
