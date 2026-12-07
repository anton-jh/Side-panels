#pragma once

#include <cstddef>
#include <cstdint>

// Destination for console text. Implemented by the USB console port and by test fakes.
// '\n' ends a line; the implementation decides how lines are terminated on the wire.
class TextOut {
public:
    void print(const char* text);
    void printf(const char* format, ...) __attribute__((format(printf, 2, 3)));

    // printf calls whose output didn't fit kFormatBufferSize (printed cut short, keeping a
    // trailing '\n') or failed to format.
    uint32_t formatErrorCount() const { return formatErrors_; }

    static constexpr std::size_t kFormatBufferSize = 256;

protected:
    ~TextOut() = default;
    virtual void write(const char* data, std::size_t length) = 0;

private:
    uint32_t formatErrors_ = 0;
};
