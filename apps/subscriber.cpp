// subscriber: receives SOME/IP IMU notifications, checks them, and reports
// message rate, lost messages (session ID gaps), inter-arrival jitter and
// end-to-end latency (sample timestamp -> arrival; same machine, same clock).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "minisdv/someip.hpp"
#include "minisdv/timing.hpp"
#include "minisdv/udp.hpp"

using namespace minisdv;

int main(int argc, char** argv) {
    std::uint16_t port = 30501;
    int duration_s = 10;
    int rate_hz = 100;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--port" && i + 1 < argc) port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        else if (a == "--duration-s" && i + 1 < argc) duration_s = std::atoi(argv[++i]);
        else if (a == "--rate" && i + 1 < argc) rate_hz = std::atoi(argv[++i]);
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }

    UdpSocket sock;
    sock.bind(port);
    sock.set_receive_timeout_ms(200);
    std::printf("[subscriber] listening on 127.0.0.1:%u for %d s\n", port, duration_s);

    const std::int64_t period_ns = 1'000'000'000ll / rate_hz;
    LatencyStats jitter, e2e;
    std::uint64_t received = 0, rejected = 0, lost = 0, last_arrival = 0;
    std::uint16_t last_session = 0;
    const std::uint64_t end = now_ns() + std::uint64_t(duration_s) * 1'000'000'000ull;
    std::uint8_t buf[256];

    while (now_ns() < end) {
        const long n = sock.receive(buf, sizeof buf);
        if (n <= 0) continue;
        const std::uint64_t arrival = now_ns();
        auto msg = someip::decode(buf, static_cast<std::size_t>(n));
        if (!msg || msg->header.service_id != someip::kImuServiceId ||
            msg->header.method_id != someip::kImuEventId) { ++rejected; continue; }
        auto sample = someip::decode_imu_payload(msg->payload);
        if (!sample) { ++rejected; continue; }

        ++received;
        const std::uint16_t s = msg->header.session_id;
        if (last_session != 0 && s != someip::next_session_id(last_session)) {
            // A new publisher instance restarts at session 1 -> not a loss.
            if (s != 1) lost += static_cast<std::uint16_t>(s - last_session - 1);
        }
        last_session = s;
        if (last_arrival != 0) jitter.add(static_cast<std::int64_t>(arrival - last_arrival) - period_ns);
        last_arrival = arrival;
        e2e.add(static_cast<std::int64_t>(arrival - sample->timestamp_ns));
    }

    std::printf("[subscriber] received=%llu  lost=%llu  rejected=%llu  rate=%.1f Hz\n",
                (unsigned long long)received, (unsigned long long)lost,
                (unsigned long long)rejected, received / double(duration_s));
    std::printf("[subscriber] inter-arrival deviation from %lld ms: %s\n",
                (long long)(period_ns / 1'000'000), jitter.summary_us().c_str());
    std::printf("[subscriber] end-to-end latency (sample->arrival): %s\n", e2e.summary_us().c_str());
    return 0;
}
