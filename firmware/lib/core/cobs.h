#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// Consistent Overhead Byte Stuffing: the encoded data never contains 0x00, so 0x00 can mark the
// end of a frame and a receiver resynchronises at the next one after any garbage (docs/link.md).

constexpr std::size_t cobsMaxEncodedSize(std::size_t length) {
    return length + length / 254 + 1;
}

// Encodes `data` into `out` (without the 0x00 delimiter). Returns the encoded length, or nothing
// if `out` is smaller than cobsMaxEncodedSize(data.size()).
std::optional<std::size_t> cobsEncode(std::span<const uint8_t> data, std::span<uint8_t> out);

// Decodes `encoded` (without the delimiter) into `out`. Returns the decoded length, or nothing if
// the input is not valid COBS or doesn't fit in `out`.
std::optional<std::size_t> cobsDecode(std::span<const uint8_t> encoded, std::span<uint8_t> out);
