#include "stun_client.h"

#include <cstring>
#include <chrono>
#include <thread>
#include <random>
#include <iostream>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
#endif

namespace lighicall {

namespace {

constexpr uint32_t kMagicCookie = 0x2112A442;
constexpr uint16_t kBindingRequest  = 0x0001;
constexpr uint16_t kBindingSuccess  = 0x0101;
constexpr uint16_t kAttrXorMapped   = 0x0020;
constexpr uint16_t kAttrMapped      = 0x0001;

void write_be16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(v & 0xFF);
}

void write_be32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<uint8_t>(v & 0xFF);
}

uint16_t read_be16(const uint8_t* p) {
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

uint32_t read_be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8)  |
           (static_cast<uint32_t>(p[3]));
}

std::array<uint8_t, 20> build_binding_request(std::array<uint8_t, 12>& txn_out) {
    std::array<uint8_t, 20> msg{};
    write_be16(msg.data() + 0, kBindingRequest);
    write_be16(msg.data() + 2, 0);
    write_be32(msg.data() + 4, kMagicCookie);

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(0, 255);
    for (int i = 0; i < 12; ++i) {
        txn_out[i] = static_cast<uint8_t>(dist(gen));
        msg[8 + i] = txn_out[i];
    }
    return msg;
}

std::optional<StunClient::Result> parse_response(const uint8_t* data, size_t len,
                                                 const std::array<uint8_t, 12>& txn) {
    if (len < 20) return std::nullopt;
    const uint16_t type = read_be16(data + 0);
    const uint16_t mlen = read_be16(data + 2);
    const uint32_t cookie = read_be32(data + 4);
    if (cookie != kMagicCookie) return std::nullopt;
    if (type != kBindingSuccess) return std::nullopt;
    if (std::memcmp(data + 8, txn.data(), 12) != 0) return std::nullopt;
    if (len < static_cast<size_t>(20 + mlen)) return std::nullopt;

    size_t off = 20;
    const size_t end = 20 + mlen;
    while (off + 4 <= end) {
        const uint16_t atype = read_be16(data + off);
        const uint16_t alen  = read_be16(data + off + 2);
        off += 4;
        if (off + alen > end) break;

        if ((atype == kAttrXorMapped || atype == kAttrMapped) && alen >= 8) {
            const uint8_t family = data[off + 1];
            uint16_t port = read_be16(data + off + 2);
            if (atype == kAttrXorMapped) {
                port ^= static_cast<uint16_t>((kMagicCookie >> 16) & 0xFFFF);
            }
            if (family == 0x01 && alen >= 8) {
                uint32_t addr = read_be32(data + off + 4);
                if (atype == kAttrXorMapped) {
                    addr ^= kMagicCookie;
                }
                char buf[INET_ADDRSTRLEN]{};
                const uint32_t net = htonl(addr);
                if (inet_ntop(AF_INET, &net, buf, sizeof(buf))) {
                    StunClient::Result r;
                    r.ip = buf;
                    r.port = port;
                    return r;
                }
            }
        }
        off += (alen + 3) & ~3u;
    }
    return std::nullopt;
}

} // namespace

std::optional<StunClient::Result> StunClient::query(UdpSocket& socket,
                                                    const std::string& stun_host,
                                                    uint16_t stun_port,
                                                    int blocking_ms) {
    if (!socket.is_open()) return std::nullopt;

    std::array<uint8_t, 12> txn{};
    const auto req = build_binding_request(txn);

    Endpoint resolved;
    resolved.port = stun_port;

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(stun_host.c_str(), nullptr, &hints, &res) == 0 && res) {
        char buf[INET_ADDRSTRLEN]{};
        auto* sin = reinterpret_cast<sockaddr_in*>(res->ai_addr);
        inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf));
        resolved.ip = buf;
        freeaddrinfo(res);
    } else {
        resolved.ip = stun_host;
    }

    if (!socket.send_to(req.data(), req.size(), resolved)) {
        std::cerr << "[STUN] send failed\n";
        return std::nullopt;
    }

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(blocking_ms);

    uint8_t buf[512];
    while (std::chrono::steady_clock::now() < deadline) {
        Endpoint from;
        const int n = socket.recv_from(buf, sizeof(buf), from);
        if (n > 0) {
            auto r = parse_response(buf, static_cast<size_t>(n), txn);
            if (r) return r;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    std::cerr << "[STUN] timeout\n";
    return std::nullopt;
}

} // namespace lighicall
