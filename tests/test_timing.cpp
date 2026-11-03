#include <gtest/gtest.h>

#include "minisdv/timing.hpp"

using minisdv::LatencyStats;

TEST(LatencyStats, BasicStatistics) {
    LatencyStats s;
    for (int v : {5, 1, 3, 2, 4}) s.add(v);
    EXPECT_EQ(s.count(), 5u);
    EXPECT_EQ(s.min(), 1);
    EXPECT_EQ(s.max(), 5);
    EXPECT_DOUBLE_EQ(s.mean(), 3.0);
    EXPECT_EQ(s.percentile(50), 3);
    EXPECT_EQ(s.percentile(100), 5);
    EXPECT_EQ(s.percentile(0), 1);
}

TEST(LatencyStats, PercentileUsesNearestRank) {
    LatencyStats s;
    for (int i = 1; i <= 100; ++i) s.add(i);
    EXPECT_EQ(s.percentile(99), 99);
    EXPECT_EQ(s.percentile(99.9), 100);   // a single outlier shows up here
}

TEST(LatencyStats, EmptyStatsThrow) {
    LatencyStats s;
    EXPECT_THROW(s.max(), std::logic_error);
    EXPECT_EQ(s.summary_us(), "no samples");
}

TEST(Timing, SleepUntilDoesNotWakeEarly) {
    const auto deadline = minisdv::now_ns() + 5'000'000ull;   // +5 ms
    minisdv::sleep_until_ns(deadline);
    EXPECT_GE(minisdv::now_ns(), deadline);
}

TEST(Timing, ClockIsMonotonic) {
    auto prev = minisdv::now_ns();
    for (int i = 0; i < 1000; ++i) {
        const auto t = minisdv::now_ns();
        EXPECT_GE(t, prev);
        prev = t;
    }
}
