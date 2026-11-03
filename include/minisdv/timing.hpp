#pragma once
// Timing helpers: monotonic clock, periodic wake-up, latency statistics,
// and best-effort real-time setup on Linux.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace minisdv {

// Monotonic time in nanoseconds (never jumps backwards, unlike wall time).
std::uint64_t now_ns();

// Sleeps until an absolute monotonic time. Absolute deadlines avoid drift:
// next = start + k * period, instead of "sleep(period)" after each step.
void sleep_until_ns(std::uint64_t deadline_ns);

// Collects wake-up latencies (actual wake time - planned wake time)
// and reports min / mean / percentiles / max.
class LatencyStats {
public:
    // Pre-allocate so add() does not allocate inside a periodic loop.
    void reserve(std::size_t n) { samples_.reserve(n); }
    void add(std::int64_t latency_ns) { samples_.push_back(latency_ns); }
    std::size_t count() const { return samples_.size(); }
    std::int64_t min() const;
    std::int64_t max() const;
    double mean() const;
    // p in [0, 100], nearest-rank method
    std::int64_t percentile(double p) const;
    std::string summary_us() const;   // human-readable, in microseconds

private:
    std::vector<std::int64_t> samples_;
};

// Tries to switch the calling thread to SCHED_FIFO with the given priority
// and lock memory (mlockall). Linux only; needs root or CAP_SYS_NICE.
// Returns a message describing what worked, never throws.
std::string try_enable_realtime(int priority);

}  // namespace minisdv
