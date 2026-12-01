#include "udp_socket.h"
#include <cstring>
#include <iostream>

namespace lighicall {

#ifdef _WIN32
bool UdpSocket::wsa_initialized_ = false;

void UdpSocket::ensure_wsa() {
    if (!wsa_initialized_) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            std::cerr << "[UdpSocket] WSAStartup failed\n";
        } else {
            wsa_initialized_ = true;
        }
    }
}
#endif

UdpSocket::UdpSocket() {
#ifdef _WIN32
    ensure_wsa();
#endif
}

UdpSocket::~UdpSocket() {
    close();
}

void UdpSocket::close() {
    if (fd_ != kInvalidSocket) {
#ifdef _WIN32
        closesocket(fd_);
#else
        ::close(fd_);
#endif
        fd_ = kInvalidSocket;
    }
}

uint16_t UdpSocket::bind(uint16_t port) {
    close();

    fd_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd_ == kInvalidSocket) {
        return 0;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (::bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        close();
        return 0;
    }

    // Get actual bound port
    socklen_t len = sizeof(addr);
    if (getsockname(fd_, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
        close();
        return 0;
    }

    return ntohs(addr.sin_port);
}

bool UdpSocket::set_nonblocking(bool enabled) {
    if (fd_ == kInvalidSocket) return false;

#ifdef _WIN32
    u_long mode = enabled ? 1 : 0;
    return ioctlsocket(fd_, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(fd_, F_GETFL, 0);
    if (flags < 0) return false;
    if (enabled) flags |= O_NONBLOCK;
    else         flags &= ~O_NONBLOCK;
    return fcntl(fd_, F_SETFL, flags) == 0;
#endif
}

bool UdpSocket::set_reuseaddr(bool enabled) {
    if (fd_ == kInvalidSocket) return false;
    int opt = enabled ? 1 : 0;
    return setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR,
                      reinterpret_cast<const char*>(&opt), sizeof(opt)) == 0;
}

bool UdpSocket::send_to(const uint8_t* data, size_t len, const Endpoint& to) {
    if (fd_ == kInvalidSocket || !to.valid() || !data || len == 0) return false;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(to.port);
    if (inet_pton(AF_INET, to.ip.c_str(), &addr.sin_addr) != 1) {
        return false;
    }

    const int sent = ::sendto(fd_, reinterpret_cast<const char*>(data),
                              static_cast<int>(len), 0,
                              reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    return sent == static_cast<int>(len);
}

int UdpSocket::recv_from(uint8_t* buffer, size_t max_len, Endpoint& from) {
    if (fd_ == kInvalidSocket || !buffer || max_len == 0) return -1;

    sockaddr_in addr{};
    socklen_t addr_len = sizeof(addr);

    const int n = ::recvfrom(fd_, reinterpret_cast<char*>(buffer),
                             static_cast<int>(max_len), 0,
                             reinterpret_cast<sockaddr*>(&addr), &addr_len);
    if (n < 0) {
#ifdef _WIN32
        const int err = WSAGetLastError();
        if (err == WSAEWOULDBLOCK) return -1;
#else
        if (errno == EAGAIN || errno == EWOULDBLOCK) return -1;
#endif
        return -1;
    }

    char ip_buf[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &addr.sin_addr, ip_buf, sizeof(ip_buf));
    from.ip   = ip_buf;
    from.port = ntohs(addr.sin_port);

    return n;
}

} // namespace lighicall
