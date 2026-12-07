#include "text_out.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

void TextOut::print(const char* text) {
    write(text, std::strlen(text));
}

void TextOut::printf(const char* format, ...) {
    char buffer[kFormatBufferSize];
    va_list args;
    va_start(args, format);
    const int result = std::vsnprintf(buffer, sizeof buffer, format, args);
    va_end(args);

    if (result < 0) {
        ++formatErrors_;
        return;
    }
    std::size_t length = static_cast<std::size_t>(result);
    if (length >= sizeof buffer) {
        ++formatErrors_;
        length = sizeof buffer - 1;
        // Keep the line ending, so the next output doesn't run on from the cut line.
        const std::size_t formatLength = std::strlen(format);
        if (formatLength > 0 && format[formatLength - 1] == '\n') {
            buffer[length - 1] = '\n';
        }
    }
    write(buffer, length);
}
