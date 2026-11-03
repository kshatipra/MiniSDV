#include "minisdv/someip.hpp"

#include <cstring>

namespace minisdv::someip {
namespace {

void put_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFF));
}
void put_u64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (int shift = 56; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFF));
}
void put_f32(std::vector<std::uint8_t>& out, float f) {
    std::uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);   // no aliasing UB
    put_u32(out, bits);
}
std::uint16_t get_u16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((p[0] << 8) | p[1]);
}
std::uint32_t get_u32(const std::uint8_t* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
}
std::uint64_t get_u64(const std::uint8_t* p) {
    return (std::uint64_t(get_u32(p)) << 32) | get_u32(p + 4);
}
float get_f32(const std::uint8_t* p) {
    std::uint32_t bits = get_u32(p);
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

}  // namespace

std::vector<std::uint8_t> encode(Header h, const std::vector<std::uint8_t>& payload) {
    // Length covers Request ID (4) + versions/type/code (4) + payload.
    h.length = static_cast<std::uint32_t>(8 + payload.size());
    std::vector<std::uint8_t> out;
    out.reserve(kHeaderSize + payload.size());
    put_u16(out, h.service_id);
    put_u16(out, h.method_id);
    put_u32(out, h.length);
    put_u16(out, h.client_id);
    put_u16(out, h.session_id);
    out.push_back(h.protocol_version);
    out.push_back(h.interface_version);
    out.push_back(static_cast<std::uint8_t>(h.message_type));
    out.push_back(h.return_code);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::optional<Message> decode(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size < kHeaderSize) return std::nullopt;
    Message m;
    m.header.service_id = get_u16(data);
    m.header.method_id = get_u16(data + 2);
    m.header.length = get_u32(data + 4);
    m.header.client_id = get_u16(data + 8);
    m.header.session_id = get_u16(data + 10);
    m.header.protocol_version = data[12];
    m.header.interface_version = data[13];
    m.header.message_type = static_cast<MessageType>(data[14]);
    m.header.return_code = data[15];

    if (m.header.protocol_version != kProtocolVersion) return std::nullopt;
    // Length field must describe exactly the bytes after the first 8.
    if (m.header.length < 8 || std::size_t(m.header.length) + 8 != size) return std::nullopt;

    m.payload.assign(data + kHeaderSize, data + size);
    return m;
}

std::vector<std::uint8_t> encode_imu_payload(const ImuSample& s) {
    std::vector<std::uint8_t> out;
    out.reserve(kImuPayloadSize);
    put_u64(out, s.timestamp_ns);
    for (float a : s.accel) put_f32(out, a);
    for (float g : s.gyro) put_f32(out, g);
    return out;
}

std::optional<ImuSample> decode_imu_payload(const std::vector<std::uint8_t>& p) {
    if (p.size() != kImuPayloadSize) return std::nullopt;
    ImuSample s;
    s.timestamp_ns = get_u64(p.data());
    for (int i = 0; i < 3; ++i) s.accel[i] = get_f32(p.data() + 8 + 4 * i);
    for (int i = 0; i < 3; ++i) s.gyro[i] = get_f32(p.data() + 20 + 4 * i);
    return s;
}

std::uint16_t next_session_id(std::uint16_t current) {
    return current == 0xFFFF ? 1 : static_cast<std::uint16_t>(current + 1);
}

}  // namespace minisdv::someip
