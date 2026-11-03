#include <gtest/gtest.h>

#include "minisdv/heartbeat.hpp"

using namespace minisdv;

constexpr std::uint64_t ms = 1'000'000ull;

TEST(Heartbeat, EncodeDecodeRoundTrip) {
    const auto bytes = encode_heartbeat({4242, 7});
    ASSERT_EQ(bytes.size(), kHeartbeatSize);
    auto hb = decode_heartbeat(bytes.data(), bytes.size());
    ASSERT_TRUE(hb.has_value());
    EXPECT_EQ(hb->pid, 4242u);
    EXPECT_EQ(hb->seq, 7u);
}

TEST(Heartbeat, RejectsWrongMagicOrSize) {
    auto bytes = encode_heartbeat({1, 1});
    bytes[0] ^= 0xFF;
    EXPECT_FALSE(decode_heartbeat(bytes.data(), bytes.size()).has_value());
    EXPECT_FALSE(decode_heartbeat(bytes.data(), 11).has_value());
}

TEST(HeartbeatMonitor, NoTimeoutBeforeFirstHeartbeat) {
    HeartbeatMonitor m(150 * ms);
    EXPECT_FALSE(m.timed_out(10'000 * ms));   // service still starting
    EXPECT_FALSE(m.alive_seen());
}

TEST(HeartbeatMonitor, TimesOutOnlyAfterTimeout) {
    HeartbeatMonitor m(150 * ms);
    m.on_heartbeat({1, 1}, 1000 * ms);
    EXPECT_FALSE(m.timed_out(1100 * ms));
    EXPECT_FALSE(m.timed_out(1150 * ms));     // exactly at the limit: still ok
    EXPECT_TRUE(m.timed_out(1151 * ms));
}

TEST(HeartbeatMonitor, RegularHeartbeatsKeepItAlive) {
    HeartbeatMonitor m(150 * ms);
    for (std::uint32_t i = 1; i <= 20; ++i) {
        m.on_heartbeat({1, i}, i * 50 * ms);
        EXPECT_FALSE(m.timed_out(i * 50 * ms + 100 * ms));
    }
    EXPECT_EQ(m.gaps(), 0u);
}

TEST(HeartbeatMonitor, CountsLostHeartbeats) {
    HeartbeatMonitor m(150 * ms);
    m.on_heartbeat({1, 1}, 0);
    m.on_heartbeat({1, 4}, 150 * ms);       // 2 and 3 were lost
    EXPECT_EQ(m.gaps(), 2u);
}

TEST(HeartbeatMonitor, NewProcessIsNotCountedAsGap) {
    HeartbeatMonitor m(150 * ms);
    m.on_heartbeat({100, 50}, 0);
    m.on_heartbeat({200, 1}, 50 * ms);      // restarted service, new pid
    EXPECT_EQ(m.gaps(), 0u);
}

TEST(HeartbeatMonitor, ResetForgetsOldInstance) {
    HeartbeatMonitor m(150 * ms);
    m.on_heartbeat({1, 1}, 0);
    m.reset();
    EXPECT_FALSE(m.alive_seen());
    EXPECT_FALSE(m.timed_out(10'000 * ms));
}
