#include "minisdv/heartbeat.hpp"

namespace minisdv {
namespace {
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFF));
}
std::uint32_t get_u32(const std::uint8_t* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
}
}  // namespace

std::vector<std::uint8_t> encode_heartbeat(const Heartbeat& hb) {
    std::vector<std::uint8_t> out;
    out.reserve(kHeartbeatSize);
    put_u32(out, kHeartbeatMagic);
    put_u32(out, hb.pid);
    put_u32(out, hb.seq);
    return out;
}

std::optional<Heartbeat> decode_heartbeat(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size != kHeartbeatSize) return std::nullopt;
    if (get_u32(data) != kHeartbeatMagic) return std::nullopt;
    return Heartbeat{get_u32(data + 4), get_u32(data + 8)};
}

void HeartbeatMonitor::on_heartbeat(const Heartbeat& hb, std::uint64_t now_ns) {
    // Same process and the sequence jumped by more than one -> packets lost.
    if (last_hb_ && last_hb_->pid == hb.pid && hb.seq > last_hb_->seq + 1)
        gaps_ += hb.seq - last_hb_->seq - 1;
    last_hb_ = hb;
    last_ns_ = now_ns;
}

bool HeartbeatMonitor::timed_out(std::uint64_t now_ns) const {
    if (!last_ns_) return false;          // never seen: still starting up
    return now_ns > *last_ns_ && now_ns - *last_ns_ > timeout_ns_;
}

void HeartbeatMonitor::reset() {
    last_ns_.reset();
    last_hb_.reset();
}

}  // namespace minisdv
