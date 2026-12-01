#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <optional>
#include <functional>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using socket_t = SOCKET;
    constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <fcntl.h>
    using socket_t = int;
    constexpr socket_t kInvalidSocket = -1;
#endif

namespace lighicall {

struct Endpoint {
    std::string ip;
    uint16_t    port = 0;

    bool valid() const { return !ip.empty() && port != 0; }

    bool operator==(const Endpoint& o) const {
        return ip == o.ip && port == o.port;
    }
};

class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // Bind to local port (0 = ephemeral). Returns actual bound port or 0 on error.
    uint16_t bind(uint16_t port = 0);

    // Set non-blocking mode
    bool set_nonblocking(bool enabled);

    // Send datagram
    bool send_to(const uint8_t* data, size_t len, const Endpoint& to);

    // Receive datagram. Returns bytes read or -1 on error / would-block.
    // max_len is capacity of buffer.
    int recv_from(uint8_t* buffer, size_t max_len, Endpoint& from);

    // Enable/disable SO_REUSEADDR
    bool set_reuseaddr(bool enabled);

    socket_t native() const { return fd_; }
    bool is_open() const { return fd_ != kInvalidSocket; }

    void close();

private:
    socket_t fd_ = kInvalidSocket;

#ifdef _WIN32
    static bool wsa_initialized_;
    static void ensure_wsa();
#endif
};

} // namespace lighicall
