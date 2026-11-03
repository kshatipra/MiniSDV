// imu_service: samples a (simulated) IMU at a fixed rate and publishes each
// sample as a SOME/IP notification over UDP. Sends an independent UDP
// heartbeat so a health manager can supervise it.
//
// Threads:
//   sampler   - periodic loop (absolute deadlines), reads IMU, pushes to ring buffer,
//               records wake-up latency
//   publisher - pops samples, encodes SOME/IP, sends UDP datagrams
//   heartbeat - sends "alive" message every 50 ms on a separate port
//
// Fault injection (for testing the health manager):
//   --crash-after-ms N  : abort() after N ms (simulates a crash)
//   --hang-after-ms N   : stop all work but stay alive (simulates a deadlock)

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>

#include "minisdv/heartbeat.hpp"
#include "minisdv/imu.hpp"
#include "minisdv/ring_buffer.hpp"
#include "minisdv/someip.hpp"
#include "minisdv/timing.hpp"
#include "minisdv/udp.hpp"

using namespace minisdv;

namespace {
std::atomic<bool> g_stop{false};
std::atomic<bool> g_hung{false};
void on_signal(int) { g_stop = true; }

struct Options {
    std::uint16_t data_port = 30501;
    std::uint16_t hb_port = 30502;
    int rate_hz = 100;
    int duration_s = 0;          // 0 = run until stopped
    int crash_after_ms = -1;
    int hang_after_ms = -1;
    bool realtime = false;
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> int {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); }
            return std::atoi(argv[++i]);
        };
        if (a == "--data-port") o.data_port = static_cast<std::uint16_t>(next());
        else if (a == "--hb-port") o.hb_port = static_cast<std::uint16_t>(next());
        else if (a == "--rate") o.rate_hz = next();
        else if (a == "--duration-s") o.duration_s = next();
        else if (a == "--crash-after-ms") o.crash_after_ms = next();
        else if (a == "--hang-after-ms") o.hang_after_ms = next();
        else if (a == "--rt") o.realtime = true;
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); std::exit(2); }
    }
    return o;
}
}  // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    const std::uint64_t period_ns = 1'000'000'000ull / static_cast<std::uint64_t>(opt.rate_hz);
    const std::uint64_t start_ns = now_ns();
    RingBuffer<ImuSample> buffer(64);      // 640 ms of headroom at 100 Hz
    LatencyStats wake_latency;
    wake_latency.reserve(static_cast<std::size_t>(opt.rate_hz) * 3600);  // 1 h, no allocation in the loop
    std::printf("[imu_service pid=%d] %d Hz, data->127.0.0.1:%u, heartbeat->127.0.0.1:%u\n",
                getpid(), opt.rate_hz, opt.data_port, opt.hb_port);

    // --- sampler thread -------------------------------------------------
    std::thread sampler([&] {
        if (opt.realtime) std::printf("[sampler] %s\n", try_enable_realtime(80).c_str());
        SimulatedImu imu(/*seed=*/42);
        std::uint64_t next = start_ns + period_ns;
        while (!g_stop) {
            sleep_until_ns(next);
            const std::uint64_t woke = now_ns();
            wake_latency.add(static_cast<std::int64_t>(woke) - static_cast<std::int64_t>(next));

            const std::uint64_t elapsed_ms = (woke - start_ns) / 1'000'000ull;
            if (opt.crash_after_ms >= 0 && elapsed_ms >= std::uint64_t(opt.crash_after_ms)) {
                std::fprintf(stderr, "[imu_service] injected crash (abort)\n");
                std::abort();
            }
            if (opt.hang_after_ms >= 0 && elapsed_ms >= std::uint64_t(opt.hang_after_ms) && !g_hung) {
                std::fprintf(stderr, "[imu_service] injected hang (stops working, stays alive)\n");
                g_hung = true;
            }
            if (g_hung) { next += period_ns; continue; }   // "stuck": produce nothing

            buffer.push(imu.read(woke));
            next += period_ns;
            if (opt.duration_s > 0 && woke - start_ns >= std::uint64_t(opt.duration_s) * 1'000'000'000ull)
                g_stop = true;
        }
        buffer.close();
    });

    // --- publisher thread -----------------------------------------------
    std::thread publisher([&] {
        UdpSocket sock;
        someip::Header h;
        h.service_id = someip::kImuServiceId;
        h.method_id = someip::kImuEventId;
        h.client_id = 0x0000;                       // notifications: no client
        h.message_type = someip::MessageType::Notification;
        std::uint16_t session = 0;
        while (!g_stop) {
            auto s = buffer.pop_for(std::chrono::milliseconds(100));
            if (!s) continue;
            session = someip::next_session_id(session);
            h.session_id = session;
            const auto msg = someip::encode(h, someip::encode_imu_payload(*s));
            sock.send_to(msg.data(), msg.size(), "127.0.0.1", opt.data_port);
        }
    });

    // --- heartbeat thread -----------------------------------------------
    std::thread heartbeat([&] {
        UdpSocket sock;
        Heartbeat hb{static_cast<std::uint32_t>(getpid()), 0};
        std::uint64_t next = now_ns();
        while (!g_stop) {
            if (!g_hung) {
                ++hb.seq;
                const auto msg = encode_heartbeat(hb);
                sock.send_to(msg.data(), msg.size(), "127.0.0.1", opt.hb_port);
            }
            next += 50'000'000ull;                  // every 50 ms
            sleep_until_ns(next);
        }
    });

    sampler.join();
    publisher.join();
    heartbeat.join();

    std::printf("[imu_service] wake-up latency: %s\n", wake_latency.summary_us().c_str());
    std::printf("[imu_service] ring buffer overwrites: %zu\n", buffer.overwrites());
    return 0;
}
