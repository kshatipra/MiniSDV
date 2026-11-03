#pragma once
// Thread-safe bounded ring buffer (multi-producer / multi-consumer).
//
// Design choices (worth explaining in an interview):
//  * Fixed capacity, allocated once in the constructor -> no heap allocation
//    while running, which keeps timing predictable.
//  * When full, the OLDEST element is overwritten. For sensor data the newest
//    sample is the most valuable; blocking the producer (the 100 Hz sampler)
//    would make it miss its period. Overwrites are counted, so data loss is
//    visible instead of silent.
//  * A mutex + condition variable keep it simple and easy to prove correct
//    (ThreadSanitizer finds no races). A lock-free SPSC buffer would avoid
//    blocking entirely and is the next step for hard real-time.

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <vector>

namespace minisdv {

template <typename T>
class RingBuffer {
public:
    explicit RingBuffer(std::size_t capacity) : buf_(capacity) {
        if (capacity == 0) throw std::invalid_argument("capacity must be > 0");
    }

    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;

    // Never blocks. Returns false if an old element had to be overwritten.
    bool push(const T& value) {
        bool overwrote = false;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            if (size_ == buf_.size()) {          // full: drop the oldest
                head_ = (head_ + 1) % buf_.size();
                --size_;
                ++overwrites_;
                overwrote = true;
            }
            buf_[(head_ + size_) % buf_.size()] = value;
            ++size_;
        }
        cv_.notify_one();
        return !overwrote;
    }

    // Non-blocking pop.
    std::optional<T> try_pop() {
        std::lock_guard<std::mutex> lock(mtx_);
        return pop_locked();
    }

    // Blocking pop with timeout. Returns nullopt on timeout or after close().
    std::optional<T> pop_for(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mtx_);
        // The predicate protects against spurious wake-ups.
        cv_.wait_for(lock, timeout, [this] { return size_ > 0 || closed_; });
        return pop_locked();
    }

    // Wakes up all waiting consumers (used for clean shutdown).
    void close() {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            closed_ = true;
        }
        cv_.notify_all();
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return size_;
    }
    std::size_t capacity() const { return buf_.size(); }
    std::size_t overwrites() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return overwrites_;
    }

private:
    std::optional<T> pop_locked() {
        if (size_ == 0) return std::nullopt;
        T value = buf_[head_];
        head_ = (head_ + 1) % buf_.size();
        --size_;
        return value;
    }

    std::vector<T> buf_;
    std::size_t head_ = 0;      // index of the oldest element
    std::size_t size_ = 0;      // number of stored elements
    std::size_t overwrites_ = 0;
    bool closed_ = false;
    mutable std::mutex mtx_;
    std::condition_variable cv_;
};

}  // namespace minisdv
