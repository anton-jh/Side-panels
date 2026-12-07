#pragma once

#include <array>
#include <cstddef>
#include <span>

// Fixed-size FIFO of bytes. When full, new bytes are refused (the oldest are kept).
template <std::size_t Capacity>
class ByteRing {
public:
    static_assert(Capacity > 0);

    // Stores as much of data as fits; returns how many bytes were stored.
    std::size_t push(const char* data, std::size_t length) {
        std::size_t stored = 0;
        while (stored < length && size_ < Capacity) {
            buffer_[(head_ + size_) % Capacity] = data[stored++];
            ++size_;
        }
        return stored;
    }

    // The oldest bytes, as one contiguous block (may be shorter than size() at the wrap point).
    std::span<const char> front() const {
        const std::size_t contiguous = Capacity - head_;
        return {buffer_.data() + head_, size_ < contiguous ? size_ : contiguous};
    }

    // Removes the n oldest bytes (n <= size()).
    void pop(std::size_t n) {
        head_ = (head_ + n) % Capacity;
        size_ -= n;
    }

    void clear() {
        head_ = 0;
        size_ = 0;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

private:
    std::array<char, Capacity> buffer_{};
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};
