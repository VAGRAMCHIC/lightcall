#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

namespace lighicall {

// Lock-free single-producer single-consumer ring buffer for PCM samples (int16_t)
class RingBuffer {
public:
    explicit RingBuffer(size_t capacity_samples)
        : capacity_(capacity_samples)
        , buffer_(capacity_samples)
        , write_pos_(0)
        , read_pos_(0)
    {}

    // Returns number of samples actually written
    size_t write(const int16_t* data, size_t samples) {
        const size_t free = free_space();
        const size_t to_write = std::min(samples, free);
        if (to_write == 0) return 0;

        const size_t wp = write_pos_.load(std::memory_order_relaxed);
        const size_t first = std::min(to_write, capacity_ - wp);
        std::memcpy(buffer_.data() + wp, data, first * sizeof(int16_t));

        if (to_write > first) {
            std::memcpy(buffer_.data(), data + first, (to_write - first) * sizeof(int16_t));
        }

        write_pos_.store((wp + to_write) % capacity_, std::memory_order_release);
        return to_write;
    }

    // Returns number of samples actually read
    size_t read(int16_t* data, size_t samples) {
        const size_t available = available_samples();
        const size_t to_read = std::min(samples, available);
        if (to_read == 0) return 0;

        const size_t rp = read_pos_.load(std::memory_order_relaxed);
        const size_t first = std::min(to_read, capacity_ - rp);
        std::memcpy(data, buffer_.data() + rp, first * sizeof(int16_t));

        if (to_read > first) {
            std::memcpy(data + first, buffer_.data(), (to_read - first) * sizeof(int16_t));
        }

        read_pos_.store((rp + to_read) % capacity_, std::memory_order_release);
        return to_read;
    }

    size_t available_samples() const {
        const size_t wp = write_pos_.load(std::memory_order_acquire);
        const size_t rp = read_pos_.load(std::memory_order_relaxed);
        if (wp >= rp) return wp - rp;
        return capacity_ - rp + wp;
    }

    size_t free_space() const {
        return capacity_ - available_samples() - 1; // keep one slot empty
    }

    void clear() {
        read_pos_.store(write_pos_.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    size_t capacity() const { return capacity_; }

private:
    const size_t capacity_;
    std::vector<int16_t> buffer_;
    std::atomic<size_t> write_pos_;
    std::atomic<size_t> read_pos_;
};

} // namespace lighicall
