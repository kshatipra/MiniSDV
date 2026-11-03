// health_manager: starts imu_service as a child process, supervises it via
// UDP heartbeats and process status, and restarts it on failure.
// Inspired by the idea of a health / execution manager in AUTOSAR Adaptive,
// but a small, simplified implementation.
//
// Two failure types are detected:
//   crash - the child process exited or was killed (waitpid)
//   hang  - the process is alive but no heartbeat arrived within the timeout
//
// Two times are measured per failure:
//   restart time - from detecting the failure until the first heartbeat of
//                  the new instance (what the health manager controls)
//   outage       - from the last good heartbeat of the old instance until the
//                  first heartbeat of the new one (what a user would notice)
//
// Usage:
//   health_manager --service ./imu_service [--timeout-ms 150] [--restarts 3]
//                  [--inject "--crash-after-ms 2000"] [-- extra service args]
// The --inject arguments are passed only to the FIRST instance, so the
// restarted service runs normally.

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "minisdv/heartbeat.hpp"
#include "minisdv/timing.hpp"
#include "minisdv/udp.hpp"

using namespace minisdv;

namespace {
volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

pid_t spawn(const std::string& path, const std::vector<std::string>& args) {
    const pid_t pid = fork();
    if (pid == 0) {
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(path.c_str()));
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execv(path.c_str(), argv.data());
        std::perror("execv");
        _exit(127);
    }
    return pid;
}

std::vector<std::string> split(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}
}  // namespace

int main(int argc, char** argv) {
    std::string service = "./imu_service";
    int timeout_ms = 150;          // 3 missed heartbeats at 50 ms
    int max_restarts = 3;
    std::uint16_t hb_port = 30502;
    std::vector<std::string> inject, extra;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--service" && i + 1 < argc) service = argv[++i];
        else if (a == "--timeout-ms" && i + 1 < argc) timeout_ms = std::atoi(argv[++i]);
        else if (a == "--restarts" && i + 1 < argc) max_restarts = std::atoi(argv[++i]);
        else if (a == "--hb-port" && i + 1 < argc) hb_port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        else if (a == "--inject" && i + 1 < argc) inject = split(argv[++i]);
        else if (a == "--") { for (++i; i < argc; ++i) extra.push_back(argv[i]); }
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    UdpSocket hb_sock;
    hb_sock.bind(hb_port);
    hb_sock.set_receive_timeout_ms(5);   // short poll, so we can also check waitpid

    HeartbeatMonitor monitor(static_cast<std::uint64_t>(timeout_ms) * 1'000'000ull);
    LatencyStats restart_times, outages;

    std::vector<std::string> args = extra;
    args.insert(args.end(), inject.begin(), inject.end());
    pid_t child = spawn(service, args);
    std::printf("[health_manager] started %s pid=%d (timeout %d ms)\n", service.c_str(), child, timeout_ms);

    int restarts = 0;
    bool recovering = false;
    std::uint64_t detected_ns = 0, last_good_ns = 0;
    std::uint8_t buf[64];

    while (!g_stop) {
        // 1) Heartbeats
        const long n = hb_sock.receive(buf, sizeof buf);
        if (n > 0) {
            if (auto hb = decode_heartbeat(buf, static_cast<std::size_t>(n)); hb && pid_t(hb->pid) == child) {
                const std::uint64_t t = now_ns();
                monitor.on_heartbeat(*hb, t);
                if (recovering) {
                    restart_times.add(static_cast<std::int64_t>(t - detected_ns));
                    outages.add(static_cast<std::int64_t>(t - last_good_ns));
                    std::printf("[health_manager] recovered: restart time %.1f ms, outage %.1f ms\n",
                                (t - detected_ns) / 1e6, (t - last_good_ns) / 1e6);
                    recovering = false;
                    if (restarts >= max_restarts) g_stop = 1;
                }
            }
        }
        if (recovering) continue;

        // 2) Failure detection
        const char* reason = nullptr;
        int status = 0;
        if (waitpid(child, &status, WNOHANG) == child) {
            reason = WIFSIGNALED(status) ? "crash (killed by signal)" : "crash (process exited)";
        } else if (monitor.timed_out(now_ns())) {
            reason = "hang (heartbeat timeout)";
            kill(child, SIGKILL);              // a hung process must be removed first
            waitpid(child, &status, 0);
        }
        if (!reason) continue;

        detected_ns = now_ns();
        last_good_ns = monitor.last_heartbeat_ns().value_or(detected_ns);
        std::printf("[health_manager] failure detected: %s, %.1f ms after last heartbeat\n",
                    reason, (detected_ns - last_good_ns) / 1e6);
        if (restarts >= max_restarts) { std::printf("[health_manager] restart limit reached\n"); break; }
        ++restarts;
        monitor.reset();
        child = spawn(service, extra);         // fault injection only on the first instance
        recovering = true;
        std::printf("[health_manager] restarted as pid=%d (restart %d/%d)\n", child, restarts, max_restarts);
    }

    kill(child, SIGTERM);
    waitpid(child, nullptr, 0);
    if (restart_times.count() > 0) {
        std::printf("[health_manager] restart time: %s\n", restart_times.summary_us().c_str());
        std::printf("[health_manager] outage:       %s\n", outages.summary_us().c_str());
    }
    return 0;
}
