#pragma once

#include <cstdint>

#include "raw_chain.h"
#include "text_out.h"

// Console views of raw chain reads (docs/shift_chain.md). Rows are labelled M1…MN for the
// modules and end+1, end+2 for the tail bytes.

// A header row, then one row per byte: levels of J1 pins 1..8, and the byte in hex.
void printRawChain(const RawChain& chain, TextOut& out);

// One line per pin whose level differs between two reads of the same chain, in chain order:
//   "12345 ms  M3 pin 5  1 -> 0"
void printRawChanges(const RawChain& before, const RawChain& after, uint32_t timeMs, TextOut& out);
