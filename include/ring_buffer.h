// Lock-free single-producer / single-consumer ring buffer.
//
// Producer thread only advances head_, consumer thread only advances tail_,
// so no mutex is required on the hot path. Capacity must be a power of two
// so the modulo can be done with a mask.
#pragma once

#include <atomic>
#include <cstddef>
#include <vector>

template <typename T>
class RingBuffer {
public:
    explicit RingBuffer(size_t capacity)
        : buf_(capacity), mask_(capacity - 1), cap_(capacity) {}

    size_t capacity() const { return cap_; }
    size_t size() const {
        size_t h = head_.load(std::memory_order_acquire);
        size_t t = tail_.load(std::memory_order_acquire);
        return h - t;
    }
    bool empty() const { return size() == 0; }
    bool full() const { return size() >= cap_; }

    // Producer side. Returns false when the buffer is full.
    bool push(const T& value) {
        size_t h = head_.load(std::memory_order_relaxed);
        size_t t = tail_.load(std::memory_order_acquire);
        if (h - t >= cap_) return false;
        buf_[h & mask_] = value;
        head_.store(h + 1, std::memory_order_release);
        return true;
    }

    // Consumer side. Returns false when the buffer is empty.
    bool pop(T& out) {
        size_t t = tail_.load(std::memory_order_relaxed);
        size_t h = head_.load(std::memory_order_acquire);
        if (t == h) return false;
        out = buf_[t & mask_];
        tail_.store(t + 1, std::memory_order_release);
        return true;
    }

private:
    std::vector<T> buf_;
    size_t mask_;
    size_t cap_;
    std::atomic<size_t> head_{0};
    std::atomic<size_t> tail_{0};
};
