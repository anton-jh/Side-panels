#pragma once

#include <optional>

// Parsers for console command arguments. Each takes a whole token and accepts nothing else.

// Decimal or 0x-hex.
std::optional<long> parseNumber(const char* text);

// "on" or "off".
std::optional<bool> parseOnOff(const char* text);
