#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

#include "minisdv/ring_buffer.hpp"

using minisdv::RingBuffer;

TEST(RingBuffer, RejectsZeroCapacity) {
    EXPECT_THROW(RingBuffer<int>(0), std::invalid_argument);
}

TEST(RingBuffer, EmptyPopReturnsNothing) {
    RingBuffer<int> rb(4);
    EXPECT_FALSE(rb.try_pop().has_value());
    EXPECT_EQ(rb.size(), 0u);
}

TEST(RingBuffer, PreservesFifoOrder) {
    RingBuffer<int> rb(4);
    rb.push(1);
    rb.push(2);
    rb.push(3);
    EXPECT_EQ(*rb.try_pop(), 1);
    EXPECT_EQ(*rb.try_pop(), 2);
    EXPECT_EQ(*rb.try_pop(), 3);
}

TEST(RingBuffer, OverwritesOldestWhenFull) {
    RingBuffer<int> rb(3);
    EXPECT_TRUE(rb.push(1));
    EXPECT_TRUE(rb.push(2));
    EXPECT_TRUE(rb.push(3));
    EXPECT_FALSE(rb.push(4));          // 1 is dropped
    EXPECT_EQ(rb.overwrites(), 1u);
    EXPECT_EQ(rb.size(), 3u);
    EXPECT_EQ(*rb.try_pop(), 2);
    EXPECT_EQ(*rb.try_pop(), 3);
    EXPECT_EQ(*rb.try_pop(), 4);
}

TEST(RingBuffer, WrapsAroundCorrectly) {
    RingBuffer<int> rb(2);
    for (int i = 0; i < 10; ++i) {
        rb.push(i);
        EXPECT_EQ(*rb.try_pop(), i);
    }
    EXPECT_EQ(rb.overwrites(), 0u);
}

TEST(RingBuffer, PopForTimesOutWhenEmpty) {
    RingBuffer<int> rb(2);
    auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(rb.pop_for(std::chrono::milliseconds(30)).has_value());
    EXPECT_GE(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(25));
}

TEST(RingBuffer, CloseWakesBlockedConsumer) {
    RingBuffer<int> rb(2);
    std::thread consumer([&] { EXPECT_FALSE(rb.pop_for(std::chrono::seconds(5)).has_value()); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto start = std::chrono::steady_clock::now();
    rb.close();
    consumer.join();
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(1));
}

// Concurrency: one producer, one consumer. Every value must arrive exactly
// once and in order (capacity is large enough that nothing is overwritten).
// Run with -DMINISDV_TSAN=ON to let ThreadSanitizer check for data races.
TEST(RingBuffer, ProducerConsumerNoLossNoReorder) {
    constexpr int kCount = 20000;
    RingBuffer<int> rb(kCount);
    std::vector<int> received;
    received.reserve(kCount);
    std::thread consumer([&] {
        while (static_cast<int>(received.size()) < kCount) {
            if (auto v = rb.pop_for(std::chrono::milliseconds(100))) received.push_back(*v);
        }
    });
    for (int i = 0; i < kCount; ++i) rb.push(i);
    consumer.join();
    ASSERT_EQ(static_cast<int>(received.size()), kCount);
    for (int i = 0; i < kCount; ++i) ASSERT_EQ(received[i], i);
    EXPECT_EQ(rb.overwrites(), 0u);
}

// Several producers at once: total count must add up (nothing lost or duplicated).
TEST(RingBuffer, MultipleProducersCountAddsUp) {
    constexpr int kProducers = 4, kPerProducer = 5000;
    RingBuffer<int> rb(kProducers * kPerProducer);
    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p)
        producers.emplace_back([&] { for (int i = 0; i < kPerProducer; ++i) rb.push(i); });
    for (auto& t : producers) t.join();
    EXPECT_EQ(rb.size(), std::size_t(kProducers * kPerProducer));
    long long sum = 0;
    while (auto v = rb.try_pop()) sum += *v;
    EXPECT_EQ(sum, kProducers * (long long)kPerProducer * (kPerProducer - 1) / 2);
}
