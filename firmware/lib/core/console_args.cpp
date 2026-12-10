#include "console_args.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>

std::optional<long> parseNumber(const char* text) {
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text, &end, 0);
    if (end == text || *end != '\0' || errno != 0) {
        return std::nullopt;
    }
    return value;
}

std::optional<bool> parseOnOff(const char* text) {
    if (std::strcmp(text, "on") == 0) {
        return true;
    }
    if (std::strcmp(text, "off") == 0) {
        return false;
    }
    return std::nullopt;
}
