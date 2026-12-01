#include "jitter_buffer.h"
#include <cstdio>
#include <vector>

using namespace lighicall;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while(0)

void run_jitter_tests() {
    std::printf("test_jitter_prebuffer_and_order...\n");
    JitterBuffer jb(40, 200); // 2 packets target

    uint8_t a[] = {1}, b[] = {2}, c[] = {3};
    CHECK(jb.push(10, a, 1, false));
    auto p0 = jb.pop();
    CHECK(p0.ready == false); // prebuffer

    CHECK(jb.push(11, b, 1, false));
    auto p1 = jb.pop();
    CHECK(p1.ready == true);
    CHECK(p1.has_packet == true);
    CHECK(p1.sequence == 10);

    auto p2 = jb.pop();
    CHECK(p2.ready == true && p2.has_packet && p2.sequence == 11);

    // gap then late fill
    CHECK(jb.push(13, c, 1, false));
    auto p3 = jb.pop();
    CHECK(p3.ready && !p3.has_packet && p3.sequence == 12); // PLC for 12
    auto p4 = jb.pop();
    CHECK(p4.ready && p4.has_packet && p4.sequence == 13);

    std::printf("jitter tests done, fails=%d\n", fails);
}

// linked from test_protocol main if we add call — for now standalone optional
