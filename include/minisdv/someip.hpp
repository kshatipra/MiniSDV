#pragma once
// Minimal SOME/IP message encoding (header + IMU payload).
//
// SOME/IP header (16 bytes, big-endian / network byte order):
//   Message ID   = Service ID (16 bit) | Method/Event ID (16 bit)
//   Length       = 32 bit, number of bytes from Request ID to end of payload
//                  (= 8 + payload size)
//   Request ID   = Client ID (16 bit) | Session ID (16 bit)
//   Protocol Version (8) = 0x01
//   Interface Version (8)
//   Message Type (8)     e.g. 0x02 = NOTIFICATION (event, no response)
//   Return Code (8)      0x00 = E_OK
//
// Scope note: this project implements the SOME/IP *wire format* for
// event notifications over UDP. It does NOT implement SOME/IP Service
// Discovery (SOME/IP-SD); the subscriber address is configured statically.
// A production system would use a stack such as vsomeip for SD.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "minisdv/imu.hpp"

namespace minisdv::someip {

constexpr std::size_t kHeaderSize = 16;
constexpr std::uint8_t kProtocolVersion = 0x01;

enum class MessageType : std::uint8_t {
    Request = 0x00,
    RequestNoReturn = 0x01,
    Notification = 0x02,
    Response = 0x80,
    Error = 0x81,
};

struct Header {
    std::uint16_t service_id = 0;
    std::uint16_t method_id = 0;     // event IDs have the top bit set (0x8000+)
    std::uint32_t length = 0;        // filled in by encode()
    std::uint16_t client_id = 0;
    std::uint16_t session_id = 0;
    std::uint8_t protocol_version = kProtocolVersion;
    std::uint8_t interface_version = 1;
    MessageType message_type = MessageType::Notification;
    std::uint8_t return_code = 0x00;  // E_OK
};

// IDs used by MiniSDV
constexpr std::uint16_t kImuServiceId = 0x1234;
constexpr std::uint16_t kImuEventId = 0x8001;
constexpr std::size_t kImuPayloadSize = 8 + 6 * 4;  // timestamp + 6 floats

// Encodes header + payload into one datagram. Sets header.length correctly.
std::vector<std::uint8_t> encode(Header header,
                                 const std::vector<std::uint8_t>& payload);

struct Message {
    Header header;
    std::vector<std::uint8_t> payload;
};

// Returns nullopt if the buffer is too short, the length field does not
// match the buffer, or the protocol version is unknown.
std::optional<Message> decode(const std::uint8_t* data, std::size_t size);

std::vector<std::uint8_t> encode_imu_payload(const ImuSample& s);
std::optional<ImuSample> decode_imu_payload(const std::vector<std::uint8_t>& p);

// Session IDs count 1..0xFFFF and skip 0 when wrapping (0 = "no session").
std::uint16_t next_session_id(std::uint16_t current);

}  // namespace minisdv::someip
