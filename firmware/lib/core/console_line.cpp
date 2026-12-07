#include "console_line.h"

namespace {

constexpr unsigned char kBackspace = 0x08;
constexpr unsigned char kDelete = 0x7F;

bool isPrintable(unsigned char c) {
    return c >= 0x20 && c <= 0x7E;
}

}  // namespace

ConsoleLine::Result ConsoleLine::feed(char c) {
    const auto byte = static_cast<unsigned char>(c);
    tokenCount_ = 0;

    if (byte == '\r' || byte == '\n') {
        return finishLine();
    }
    if (byte == kBackspace || byte == kDelete) {
        if (!overflowed_ && length_ > 0) {
            --length_;
        }
        return Result::Pending;
    }
    if (byte != '\t' && !isPrintable(byte)) {
        return Result::Pending;
    }
    if (length_ == kMaxLength) {
        overflowed_ = true;
        return Result::Pending;
    }
    text_[length_++] = byte == '\t' ? ' ' : c;  // a tab separates tokens like a space
    return Result::Pending;
}

ConsoleLine::Result ConsoleLine::finishLine() {
    const std::size_t length = length_;
    length_ = 0;

    if (overflowed_) {
        overflowed_ = false;
        return Result::TooLong;
    }

    text_[length] = '\0';
    std::size_t i = 0;
    while (i < length) {
        while (i < length && text_[i] == ' ') {
            text_[i++] = '\0';
        }
        if (i == length) {
            break;
        }
        if (tokenCount_ == kMaxTokens) {
            tokenCount_ = 0;
            return Result::TooManyTokens;
        }
        tokens_[tokenCount_++] = &text_[i];
        while (i < length && text_[i] != ' ') {
            ++i;
        }
    }
    return tokenCount_ == 0 ? Result::Pending : Result::Line;
}
