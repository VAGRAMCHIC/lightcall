#include "jitter_buffer.h"

#include <algorithm>

namespace lighicall {

JitterBuffer::JitterBuffer(int target_ms, int max_ms)
    : target_ms_(std::max(target_ms, kFrameMs))
    , max_ms_(std::max(max_ms, target_ms_))
    , max_packets_(std::max(1, max_ms_ / kFrameMs))
{}

bool JitterBuffer::push(uint16_t sequence, const uint8_t* data, size_t len, bool fec) {
    std::lock_guard lock(mu_);

    if (!started_) {
        Node n;
        n.sequence = sequence;
        n.fec = fec;
        n.payload.assign(data, data + len);
        queue_.push_back(std::move(n));
        next_seq_ = sequence;
        started_ = true;
        return true;
    }

    const int16_t diff = seq_diff(sequence, next_seq_);
    if (diff < 0) {
        dropped_late_++;
        return false;
    }

    for (const auto& n : queue_) {
        if (n.sequence == sequence) {
            dropped_dup_++;
            return false;
        }
    }

    Node n;
    n.sequence = sequence;
    n.fec = fec;
    n.payload.assign(data, data + len);

    auto it = std::find_if(queue_.begin(), queue_.end(), [&](const Node& x) {
        return seq_diff(x.sequence, sequence) > 0;
    });
    queue_.insert(it, std::move(n));

    while (static_cast<int>(queue_.size()) > max_packets_) {
        if (queue_.front().sequence == next_seq_) {
            next_seq_++;
        }
        queue_.pop_front();
        dropped_late_++;
    }

    return true;
}

JitterBuffer::PopResult JitterBuffer::pop() {
    std::lock_guard lock(mu_);
    PopResult r;

    if (!started_) {
        return r;
    }

    const int need = std::max(1, target_ms_ / kFrameMs);

    // Initial prebuffer: wait until we have enough packets
    if (!playing_) {
        if (static_cast<int>(queue_.size()) < need) {
            return r; // not ready — caller outputs silence
        }
        playing_ = true;
    }

    r.ready = true;

    if (!queue_.empty() && queue_.front().sequence == next_seq_) {
        r.has_packet = true;
        r.sequence   = queue_.front().sequence;
        r.fec        = queue_.front().fec;
        r.payload    = std::move(queue_.front().payload);
        queue_.pop_front();
        next_seq_++;
        return r;
    }

    // Gap — PLC
    r.has_packet = false;
    r.sequence   = next_seq_;
    next_seq_++;
    plc_frames_++;

    while (!queue_.empty() && seq_diff(queue_.front().sequence, next_seq_) < 0) {
        queue_.pop_front();
        dropped_late_++;
    }

    return r;
}

void JitterBuffer::reset() {
    std::lock_guard lock(mu_);
    queue_.clear();
    started_ = false;
    playing_ = false;
    next_seq_ = 0;
}

int JitterBuffer::size_ms() const {
    std::lock_guard lock(mu_);
    return static_cast<int>(queue_.size()) * kFrameMs;
}

} // namespace lighicall
