#pragma once
// IMU sample type and a simulated IMU.
//
// There is no physical sensor in this setup, so SimulatedImu produces
// deterministic, physically plausible data (slow rotation around Z plus
// optional noise from a seeded generator). Same seed -> same data, which
// makes tests reproducible. A real driver (e.g. MPU-6050 over I2C) would
// implement the same ImuSource interface.

#include <cstdint>
#include <random>

namespace minisdv {

struct ImuSample {
    std::uint64_t timestamp_ns = 0;   // monotonic time of the sample
    float accel[3] = {0, 0, 0};       // m/s^2
    float gyro[3] = {0, 0, 0};        // rad/s
};

class ImuSource {
public:
    virtual ~ImuSource() = default;
    virtual ImuSample read(std::uint64_t timestamp_ns) = 0;
};

class SimulatedImu : public ImuSource {
public:
    // noise_std = 0 gives a perfectly clean signal (useful for tests).
    explicit SimulatedImu(std::uint32_t seed = 42, float noise_std = 0.02f);
    ImuSample read(std::uint64_t timestamp_ns) override;

    static constexpr float kGravity = 9.80665f;
    static constexpr float kYawRate = 0.5f;   // rad/s around Z

private:
    std::mt19937 rng_;
    std::normal_distribution<float> noise_;
    float noise_std_;
};

}  // namespace minisdv
