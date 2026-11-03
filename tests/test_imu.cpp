#include <gtest/gtest.h>

#include <cmath>

#include "minisdv/imu.hpp"

using minisdv::SimulatedImu;

TEST(SimulatedImu, SameSeedGivesSameData) {
    SimulatedImu a(7), b(7);
    for (int i = 0; i < 100; ++i) {
        const auto t = static_cast<std::uint64_t>(i) * 10'000'000ull;
        const auto sa = a.read(t), sb = b.read(t);
        for (int k = 0; k < 3; ++k) {
            EXPECT_EQ(sa.accel[k], sb.accel[k]);
            EXPECT_EQ(sa.gyro[k], sb.gyro[k]);
        }
    }
}

TEST(SimulatedImu, NoiselessSignalIsPhysicallyPlausible) {
    SimulatedImu imu(1, /*noise_std=*/0.0f);
    const auto s = imu.read(123'000'000ull);
    EXPECT_EQ(s.timestamp_ns, 123'000'000ull);
    EXPECT_FLOAT_EQ(s.accel[2], SimulatedImu::kGravity);   // lying flat
    EXPECT_FLOAT_EQ(s.gyro[2], SimulatedImu::kYawRate);    // constant yaw rate
    const float horiz = std::sqrt(s.accel[0] * s.accel[0] + s.accel[1] * s.accel[1]);
    EXPECT_NEAR(horiz, 0.1f, 1e-5f);                      // vibration amplitude
}

TEST(SimulatedImu, NoiseHasExpectedSpread) {
    SimulatedImu imu(3, 0.02f);
    double sum = 0, sum_sq = 0;
    const int n = 5000;
    for (int i = 0; i < n; ++i) {
        const float g = imu.read(0).gyro[0];    // pure noise channel
        sum += g;
        sum_sq += double(g) * g;
    }
    const double mean = sum / n;
    const double stddev = std::sqrt(sum_sq / n - mean * mean);
    EXPECT_NEAR(mean, 0.0, 0.002);
    EXPECT_NEAR(stddev, 0.02, 0.002);
}
