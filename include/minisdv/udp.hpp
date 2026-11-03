#pragma once
// Very small RAII wrapper around a UDP socket (POSIX, works on Linux/macOS).

#include <cstddef>
#include <cstdint>
#include <string>

namespace minisdv {

class UdpSocket {
public:
    UdpSocket();                       // creates the socket, throws on failure
    ~UdpSocket();                      // closes it (RAII)
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    void bind(std::uint16_t port);     // listen on 127.0.0.1:port
    void set_receive_timeout_ms(int ms);
    bool send_to(const std::uint8_t* data, std::size_t size,
                 const std::string& host, std::uint16_t port);
    // Returns number of bytes, or -1 on timeout/error.
    long receive(std::uint8_t* buf, std::size_t capacity);

private:
    int fd_ = -1;
};

}  // namespace minisdv
