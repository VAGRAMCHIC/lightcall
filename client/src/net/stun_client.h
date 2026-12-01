#pragma once

#include "udp_socket.h"

#include <cstdint>
#include <string>
#include <optional>
#include <array>

namespace lighicall {

// Minimal STUN Binding (RFC 5389) — XOR-MAPPED-ADDRESS only.
class StunClient {
public:
    struct Result {
        std::string ip;
        uint16_t    port = 0;
    };

    // Perform Binding Request through an already-bound UDP socket (must be the
    // same socket used for voice, otherwise the mapped port is useless).
    // blocking_ms: how long to wait for a response.
    static std::optional<Result> query(UdpSocket& socket,
                                       const std::string& stun_host,
                                       uint16_t stun_port = 3478,
                                       int blocking_ms = 1500);

    static constexpr const char* kDefaultServer = "stun.l.google.com";
    static constexpr uint16_t    kDefaultPort   = 19302;
};

} // namespace lighicall
