#include "cobs.h"

namespace {

constexpr uint8_t kMaxCode = 0xFF;  // a block of 254 non-zero bytes with no zero after it

}  // namespace

std::optional<std::size_t> cobsEncode(std::span<const uint8_t> data, std::span<uint8_t> out) {
    if (out.size() < cobsMaxEncodedSize(data.size())) {
        return std::nullopt;
    }
    std::size_t codeIndex = 0;  // where the current block's length byte goes
    std::size_t length = 1;
    uint8_t code = 1;
    for (const uint8_t byte : data) {
        if (byte != 0) {
            out[length++] = byte;
            ++code;
        }
        if (byte == 0 || code == kMaxCode) {
            out[codeIndex] = code;
            codeIndex = length++;
            code = 1;
        }
    }
    out[codeIndex] = code;
    return length;
}

std::optional<std::size_t> cobsDecode(std::span<const uint8_t> encoded, std::span<uint8_t> out) {
    std::size_t in = 0;
    std::size_t length = 0;
    while (in < encoded.size()) {
        const uint8_t code = encoded[in++];
        if (code == 0) {
            return std::nullopt;
        }
        for (uint8_t i = 1; i < code; ++i) {
            if (in == encoded.size() || encoded[in] == 0 || length == out.size()) {
                return std::nullopt;
            }
            out[length++] = encoded[in++];
        }
        // Each block except a full one and the last ends with a zero in the data.
        if (code != kMaxCode && in < encoded.size()) {
            if (length == out.size()) {
                return std::nullopt;
            }
            out[length++] = 0;
        }
    }
    return length;
}
