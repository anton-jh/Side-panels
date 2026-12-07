#pragma once

#include <string>

#include "text_out.h"

// TextOut that collects everything written, for assertions.
class StringOut final : public TextOut {
public:
    std::string text;

private:
    void write(const char* data, std::size_t length) override { text.append(data, length); }
};
