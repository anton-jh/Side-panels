#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// Assembles console input bytes into lines and splits each line into tokens separated by spaces
// or tabs. CR, LF and CRLF all end a line. Backspace/DEL edit. Other non-printable bytes are
// ignored.
class ConsoleLine {
public:
    static constexpr std::size_t kMaxLength = 96;
    static constexpr std::size_t kMaxTokens = 8;

    enum class Result : uint8_t {
        Pending,        // no complete line yet (or an empty line was skipped)
        Line,           // tokens() holds the line
        TooLong,        // the line was longer than kMaxLength and was discarded
        TooManyTokens,  // the line had more than kMaxTokens tokens and was discarded
    };

    Result feed(char c);

    // The tokens of the last line that returned Result::Line. Valid until the next feed().
    std::span<const char* const> tokens() const { return {tokens_.data(), tokenCount_}; }

private:
    Result finishLine();

    std::array<char, kMaxLength + 1> text_{};
    std::size_t length_ = 0;
    bool overflowed_ = false;
    std::array<const char*, kMaxTokens> tokens_{};
    std::size_t tokenCount_ = 0;
};
