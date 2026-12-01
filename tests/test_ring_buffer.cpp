#include "ring_buffer.h"

#include <cstdio>
#include <vector>
#include <cstring>

using namespace lighicall;

static int g_rb_failed = 0;

#define CHECK_RB(cond) do { \
    if (!(cond)) { \
        std::printf("FAIL: %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        ++g_rb_failed; \
    } \
} while(0)

void run_ring_buffer_tests() {
    std::printf("test_ring_buffer_basic...\n");

    RingBuffer rb(16); // small for testing

    CHECK_RB(rb.available_samples() == 0);
    CHECK_RB(rb.free_space() == 15); // capacity-1

    int16_t src[8] = {1,2,3,4,5,6,7,8};
    size_t written = rb.write(src, 8);
    CHECK_RB(written == 8);
    CHECK_RB(rb.available_samples() == 8);

    int16_t dst[16]{};
    size_t read = rb.read(dst, 4);
    CHECK_RB(read == 4);
    CHECK_RB(dst[0] == 1 && dst[3] == 4);
    CHECK_RB(rb.available_samples() == 4);

    read = rb.read(dst, 10);
    CHECK_RB(read == 4);
    CHECK_RB(dst[0] == 5 && dst[3] == 8);
    CHECK_RB(rb.available_samples() == 0);

    // Wrap-around
    std::printf("test_ring_buffer_wrap...\n");
    written = rb.write(src, 8);
    CHECK_RB(written == 8);
    // Fill almost full
    int16_t more[6] = {9,10,11,12,13,14};
    written = rb.write(more, 6);
    CHECK_RB(written == 6); // 8+6=14, free was 15

    read = rb.read(dst, 14);
    CHECK_RB(read == 14);
    CHECK_RB(dst[0] == 1 && dst[7] == 8);
    CHECK_RB(dst[8] == 9 && dst[13] == 14);

    // Overfill protection
    std::printf("test_ring_buffer_overflow...\n");
    written = rb.write(src, 8);
    CHECK_RB(written == 8);
    written = rb.write(src, 8); // only 7 free left
    CHECK_RB(written == 7);
    CHECK_RB(rb.free_space() == 0);

    if (g_rb_failed == 0) {
        std::printf("Ring buffer tests OK\n");
    } else {
        std::printf("%d ring buffer checks failed\n", g_rb_failed);
    }
}
