#ifndef SINGLEEAR_RING_BUFFER_H
#define SINGLEEAR_RING_BUFFER_H

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <vector>

// 单生产者单消费者固定容量环形缓冲，用于音频回调线程之间无锁传递 PCM
template <typename T>
class RingBuffer {
public:
    explicit RingBuffer(size_t capacity) : data_(capacity), capacity_(capacity) {}

    size_t write(const T* src, size_t count) {
        const size_t w = writePos_.load(std::memory_order_relaxed);
        const size_t r = readPos_.load(std::memory_order_acquire);
        const size_t freeSpace = (r > w) ? (r - w - 1) : (capacity_ - w + r - 1);
        const size_t n = std::min(count, freeSpace);
        for (size_t i = 0; i < n; ++i) {
            data_[(w + i) % capacity_] = src[i];
        }
        writePos_.store((w + n) % capacity_, std::memory_order_release);
        return n;
    }

    size_t read(T* dst, size_t count) {
        const size_t r = readPos_.load(std::memory_order_relaxed);
        const size_t w = writePos_.load(std::memory_order_acquire);
        const size_t available = (w >= r) ? (w - r) : (capacity_ - r + w);
        const size_t n = std::min(count, available);
        for (size_t i = 0; i < n; ++i) {
            dst[i] = data_[(r + i) % capacity_];
        }
        readPos_.store((r + n) % capacity_, std::memory_order_release);
        return n;
    }

    size_t available() const {
        const size_t r = readPos_.load(std::memory_order_acquire);
        const size_t w = writePos_.load(std::memory_order_acquire);
        return (w >= r) ? (w - r) : (capacity_ - r + w);
    }

    void clear() {
        readPos_.store(0, std::memory_order_release);
        writePos_.store(0, std::memory_order_release);
    }

private:
    std::vector<T> data_;
    size_t capacity_;
    std::atomic<size_t> readPos_{0};
    std::atomic<size_t> writePos_{0};
};

#endif  // SINGLEEAR_RING_BUFFER_H
