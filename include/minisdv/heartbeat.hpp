#pragma once
// Heartbeat messages and the monitor logic used by the health manager.
//
// The heartbeat runs on its own UDP port and its own thread, separate from
// the data path. Reason: a service can keep sending data while being stuck
// in part of its logic, or the data stream can pause legitimately. A small,
// independent "I'm alive" signal makes failure detection simple and fast.
//
// HeartbeatMonitor is pure logic with the current time passed in, so the
// timeout behaviour can be unit-tested without real sleeps.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace minisdv {

struct Heartbeat {
    std::uint32_t pid = 0;   // process ID of the sender
    std::uint32_t seq = 0;   // increments with every heartbeat
};

constexpr std::uint32_t kHeartbeatMagic = 0x48425431;  // "HBT1"
constexpr std::size_t kHeartbeatSize = 12;

std::vector<std::uint8_t> encode_heartbeat(const Heartbeat& hb);
std::optional<Heartbeat> decode_heartbeat(const std::uint8_t* data, std::size_t size);

class HeartbeatMonitor {
public:
    explicit HeartbeatMonitor(std::uint64_t timeout_ns) : timeout_ns_(timeout_ns) {}

    // Call when a heartbeat arrives.
    void on_heartbeat(const Heartbeat& hb, std::uint64_t now_ns);

    // True if a heartbeat was received before and none came within timeout.
    bool timed_out(std::uint64_t now_ns) const;

    // True once at least one heartbeat has been seen since the last reset.
    bool alive_seen() const { return last_ns_.has_value(); }

    // Number of heartbeats whose sequence number jumped (lost packets).
    std::uint32_t gaps() const { return gaps_; }
    std::optional<std::uint64_t> last_heartbeat_ns() const { return last_ns_; }

    // Forget the old instance (called when a service is restarted).
    void reset();

private:
    std::uint64_t timeout_ns_;
    std::optional<std::uint64_t> last_ns_;
    std::optional<Heartbeat> last_hb_;
    std::uint32_t gaps_ = 0;
};

}  // namespace minisdv
