#include "minisdv/imu.hpp"

#include <cmath>

namespace minisdv {

SimulatedImu::SimulatedImu(std::uint32_t seed, float noise_std)
    : rng_(seed), noise_(0.0f, 1.0f), noise_std_(noise_std) {}

ImuSample SimulatedImu::read(std::uint64_t timestamp_ns) {
    ImuSample s;
    s.timestamp_ns = timestamp_ns;
    const double t = static_cast<double>(timestamp_ns) * 1e-9;
    const float n = noise_std_;
    auto noise = [&] { return n > 0.0f ? n * noise_(rng_) : 0.0f; };

    // Device lies flat (gravity on Z) and rotates slowly around Z.
    // A small sinusoidal vibration on X/Y makes the signal non-trivial.
    s.accel[0] = static_cast<float>(0.1 * std::sin(2.0 * M_PI * 1.0 * t)) + noise();
    s.accel[1] = static_cast<float>(0.1 * std::cos(2.0 * M_PI * 1.0 * t)) + noise();
    s.accel[2] = kGravity + noise();
    s.gyro[0] = noise();
    s.gyro[1] = noise();
    s.gyro[2] = kYawRate + noise();
    return s;
}

}  // namespace minisdv
