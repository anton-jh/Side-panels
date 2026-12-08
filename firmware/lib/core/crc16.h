#pragma once

#include <cstdint>
#include <span>

// CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, no reflection, no final XOR.
// Check value: "123456789" -> 0x29B1.
uint16_t crc16(std::span<const uint8_t> data);
