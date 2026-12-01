#include "voice_protocol.h"

#include <cstdio>
#include <cstring>
#include <vector>
#include <cassert>

using namespace voice;

static int g_failed = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::printf("FAIL: %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        ++g_failed; \
    } \
} while(0)

static void test_voice_packet_roundtrip() {
    std::printf("test_voice_packet_roundtrip...\n");

    uint8_t payload[] = {0x01, 0x02, 0x03, 0x04, 0x05};
    VoicePacket in;
    in.sequence  = 12345;
    in.timestamp = 200;
    in.fec       = true;
    in.marker    = true;
    in.dtx       = false;
    in.payload   = {payload, sizeof(payload)};

    uint8_t buf[64]{};
    const size_t written = pack_voice_packet(in, buf, sizeof(buf));
    CHECK(written == kVoiceHeaderSize + sizeof(payload));
    CHECK(written == 9);

    auto out = unpack_voice_packet({buf, written});
    CHECK(out.has_value());
    CHECK(out->sequence  == 12345);
    CHECK(out->timestamp == 200);
    CHECK(out->fec       == true);
    CHECK(out->marker    == true);
    CHECK(out->dtx       == false);
    CHECK(out->payload.size() == 5);
    CHECK(std::memcmp(out->payload.data(), payload, 5) == 0);
}

static void test_voice_packet_dtx() {
    std::printf("test_voice_packet_dtx...\n");

    VoicePacket in;
    in.sequence  = 1;
    in.timestamp = 1;
    in.dtx       = true;
    in.payload   = {};

    uint8_t buf[16]{};
    const size_t written = pack_voice_packet(in, buf, sizeof(buf));
    CHECK(written == kVoiceHeaderSize);

    auto out = unpack_voice_packet({buf, written});
    CHECK(out.has_value());
    CHECK(out->dtx == true);
    CHECK(out->payload.empty());
}

static void test_receiver_report() {
    std::printf("test_receiver_report...\n");

    ReceiverReport in;
    in.highest_sequence = 1000;
    in.packets_lost     = 5;
    in.jitter_ms        = 12;
    in.rtt_ms           = 45;

    uint8_t buf[32]{};
    const size_t written = pack_receiver_report(in, buf, sizeof(buf));
    CHECK(written == 10);

    auto out = unpack_receiver_report({buf, written});
    CHECK(out.has_value());
    CHECK(out->highest_sequence == 1000);
    CHECK(out->packets_lost     == 5);
    CHECK(out->jitter_ms        == 12);
    CHECK(out->rtt_ms           == 45);
}

static void test_nack() {
    std::printf("test_nack...\n");

    Nack in;
    in.count = 3;
    in.sequences[0] = 10;
    in.sequences[1] = 11;
    in.sequences[2] = 15;

    uint8_t buf[32]{};
    const size_t written = pack_nack(in, buf, sizeof(buf));
    CHECK(written == 2 + 1 + 3 * 2);

    auto out = unpack_nack({buf, written});
    CHECK(out.has_value());
    CHECK(out->count == 3);
    CHECK(out->sequences[0] == 10);
    CHECK(out->sequences[1] == 11);
    CHECK(out->sequences[2] == 15);
}

static void test_ping_pong() {
    std::printf("test_ping_pong...\n");

    PingPong in;
    in.token = 0xDEADBEEF;

    uint8_t buf[16]{};
    size_t written = pack_ping(in, buf, sizeof(buf));
    CHECK(written == 6);

    auto out_ping = unpack_ping({buf, written});
    CHECK(out_ping.has_value());
    CHECK(out_ping->token == 0xDEADBEEF);

    written = pack_pong(in, buf, sizeof(buf));
    CHECK(written == 6);

    auto out_pong = unpack_pong({buf, written});
    CHECK(out_pong.has_value());
    CHECK(out_pong->token == 0xDEADBEEF);
}

static void test_packet_type() {
    std::printf("test_packet_type...\n");

    uint8_t voice_hdr = (kPacketTypeVoice << 6);
    uint8_t ctrl_hdr  = (kPacketTypeControl << 6);

    CHECK(get_packet_type({&voice_hdr, 1}) == kPacketTypeVoice);
    CHECK(get_packet_type({&ctrl_hdr, 1})  == kPacketTypeControl);
    CHECK(get_packet_type({}) == -1);
}

// Forward declare ring buffer tests
void run_ring_buffer_tests();

int main() {
    std::printf("=== LighiCall protocol tests ===\n");
    test_voice_packet_roundtrip();
    test_voice_packet_dtx();
    test_receiver_report();
    test_nack();
    test_ping_pong();
    test_packet_type();

    std::printf("\n=== Ring buffer tests ===\n");
    run_ring_buffer_tests();

    if (g_failed == 0) {
        std::printf("\nAll tests passed.\n");
        return 0;
    }
    std::printf("\n%d test(s) failed.\n", g_failed);
    return 1;
}
