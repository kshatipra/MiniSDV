#include <gtest/gtest.h>

#include "minisdv/someip.hpp"

using namespace minisdv;
using namespace minisdv::someip;

TEST(SomeIp, HeaderIsBigEndianAndSixteenBytes) {
    Header h;
    h.service_id = 0x1234;
    h.method_id = 0x8001;
    h.client_id = 0xABCD;
    h.session_id = 0x0102;
    h.interface_version = 3;
    h.message_type = MessageType::Notification;
    const std::vector<std::uint8_t> payload = {0xAA, 0xBB};
    const auto bytes = encode(h, payload);

    ASSERT_EQ(bytes.size(), kHeaderSize + 2);
    const std::vector<std::uint8_t> expected = {
        0x12, 0x34, 0x80, 0x01,   // message id
        0x00, 0x00, 0x00, 0x0A,   // length = 8 + 2
        0xAB, 0xCD, 0x01, 0x02,   // request id
        0x01, 0x03, 0x02, 0x00,   // proto ver, iface ver, type, return code
        0xAA, 0xBB};
    EXPECT_EQ(bytes, expected);
}

TEST(SomeIp, EncodeDecodeRoundTrip) {
    Header h;
    h.service_id = kImuServiceId;
    h.method_id = kImuEventId;
    h.session_id = 77;
    const std::vector<std::uint8_t> payload = {1, 2, 3, 4, 5};
    const auto bytes = encode(h, payload);
    auto m = decode(bytes.data(), bytes.size());
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->header.service_id, kImuServiceId);
    EXPECT_EQ(m->header.method_id, kImuEventId);
    EXPECT_EQ(m->header.session_id, 77);
    EXPECT_EQ(m->header.length, 8u + 5u);
    EXPECT_EQ(m->header.message_type, MessageType::Notification);
    EXPECT_EQ(m->payload, payload);
}

TEST(SomeIp, EmptyPayloadHasLengthEight) {
    const auto bytes = encode(Header{}, {});
    auto m = decode(bytes.data(), bytes.size());
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->header.length, 8u);
    EXPECT_TRUE(m->payload.empty());
}

TEST(SomeIp, RejectsTooShortBuffer) {
    const std::uint8_t data[10] = {};
    EXPECT_FALSE(decode(data, sizeof data).has_value());
    EXPECT_FALSE(decode(nullptr, 0).has_value());
}

TEST(SomeIp, RejectsLengthMismatch) {
    auto bytes = encode(Header{}, {1, 2, 3});
    bytes.pop_back();                     // truncated datagram
    EXPECT_FALSE(decode(bytes.data(), bytes.size()).has_value());
}

TEST(SomeIp, RejectsUnknownProtocolVersion) {
    auto bytes = encode(Header{}, {});
    bytes[12] = 0x02;
    EXPECT_FALSE(decode(bytes.data(), bytes.size()).has_value());
}

TEST(SomeIp, ImuPayloadRoundTripIsExact) {
    ImuSample s;
    s.timestamp_ns = 0x0123456789ABCDEFull;
    s.accel[0] = 0.1f; s.accel[1] = -0.2f; s.accel[2] = 9.80665f;
    s.gyro[0] = 0.0f;  s.gyro[1] = -1.5e-3f; s.gyro[2] = 0.5f;
    const auto p = encode_imu_payload(s);
    ASSERT_EQ(p.size(), kImuPayloadSize);
    auto d = decode_imu_payload(p);
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d->timestamp_ns, s.timestamp_ns);
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(d->accel[i], s.accel[i]);   // bit-exact, no rounding
        EXPECT_EQ(d->gyro[i], s.gyro[i]);
    }
}

TEST(SomeIp, RejectsWrongImuPayloadSize) {
    EXPECT_FALSE(decode_imu_payload(std::vector<std::uint8_t>(31)).has_value());
}

TEST(SomeIp, SessionIdWrapsAndSkipsZero) {
    EXPECT_EQ(next_session_id(0), 1);
    EXPECT_EQ(next_session_id(1), 2);
    EXPECT_EQ(next_session_id(0xFFFE), 0xFFFF);
    EXPECT_EQ(next_session_id(0xFFFF), 1);
}
