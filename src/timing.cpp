#include "minisdv/timing.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <stdexcept>
#include <time.h>

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#endif

namespace minisdv {

std::uint64_t now_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return std::uint64_t(ts.tv_sec) * 1'000'000'000ull + std::uint64_t(ts.tv_nsec);
}

void sleep_until_ns(std::uint64_t deadline_ns) {
#ifdef __linux__
    // Absolute sleep on the monotonic clock: the kernel wakes us at the
    // deadline, so delays in one cycle do not shift all later cycles.
    timespec ts{};
    ts.tv_sec = static_cast<time_t>(deadline_ns / 1'000'000'000ull);
    ts.tv_nsec = static_cast<long>(deadline_ns % 1'000'000'000ull);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
#else
    // Portable fallback (macOS has no clock_nanosleep).
    const std::uint64_t now = now_ns();
    if (deadline_ns > now) {
        const std::uint64_t d = deadline_ns - now;
        timespec ts{static_cast<time_t>(d / 1'000'000'000ull), static_cast<long>(d % 1'000'000'000ull)};
        while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
        }
    }
#endif
}

std::int64_t LatencyStats::min() const {
    if (samples_.empty()) throw std::logic_error("no samples");
    return *std::min_element(samples_.begin(), samples_.end());
}

std::int64_t LatencyStats::max() const {
    if (samples_.empty()) throw std::logic_error("no samples");
    return *std::max_element(samples_.begin(), samples_.end());
}

double LatencyStats::mean() const {
    if (samples_.empty()) throw std::logic_error("no samples");
    const long double sum = std::accumulate(samples_.begin(), samples_.end(), 0.0L);
    return static_cast<double>(sum / samples_.size());
}

std::int64_t LatencyStats::percentile(double p) const {
    if (samples_.empty()) throw std::logic_error("no samples");
    if (p < 0.0 || p > 100.0) throw std::invalid_argument("p must be in [0,100]");
    std::vector<std::int64_t> sorted = samples_;
    std::sort(sorted.begin(), sorted.end());
    // Nearest-rank: smallest value with at least p% of samples <= it.
    std::size_t rank = static_cast<std::size_t>(std::ceil(p / 100.0 * sorted.size()));
    if (rank == 0) rank = 1;
    return sorted[rank - 1];
}

std::string LatencyStats::summary_us() const {
    if (samples_.empty()) return "no samples";
    char buf[256];
    std::snprintf(buf, sizeof buf,
                  "n=%zu  min=%.1f  mean=%.1f  p50=%.1f  p99=%.1f  p99.9=%.1f  max=%.1f  [us]",
                  samples_.size(), min() / 1e3, mean() / 1e3, percentile(50) / 1e3,
                  percentile(99) / 1e3, percentile(99.9) / 1e3, max() / 1e3);
    return buf;
}

std::string try_enable_realtime(int priority) {
#ifdef __linux__
    std::string msg;
    // Lock all current and future memory: avoids page faults in the loop.
    if (mlockall(MCL_CURRENT | MCL_FUTURE) == 0) msg += "mlockall ok; ";
    else msg += std::string("mlockall failed (") + std::strerror(errno) + "); ";

    sched_param sp{};
    sp.sched_priority = priority;
    const int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc == 0) msg += "SCHED_FIFO priority " + std::to_string(priority);
    else msg += std::string("SCHED_FIFO failed (") + std::strerror(rc) +
                "), running as SCHED_OTHER - run with sudo for real-time";
    return msg;
#else
    (void)priority;
    return "real-time scheduling not available on this OS (Linux only)";
#endif
}

}  // namespace minisdv
