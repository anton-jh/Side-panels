#pragma once

#include <cstdint>

#include "input_state.h"
#include "text_out.h"
#include "wiring_types.h"

// Console views of a unit's InputState (docs/console.md). Encoders and rotaries are numbered from 1
// in wiring-table order; rotary positions are shown 1..12 as on the switch; analog channels 0..7.

// Every scanned field: ready, the active pins per module after debouncing, encoder counts, rotary
// positions, the used analog channels, and the scanner's diagnostic counters. linkRxErrors is the
// link's (unit B stamps it on core 0 before sending) and shows in the `link` view.
void printInputs(const InputState& state, const ScannerWiring& wiring, TextOut& out);

// One line per change between two states of the same unit:
//   "12345 ms  M3 pin 5 on", "... encoder 1  12 -> 13", "... rotary 1  4 -> 5",
//   "... ch 0  1183 -> 1190 mV", "... ready yes", "... rotary_invalid  0 -> 1"
// Pins that belong to an encoder or rotary are left out: their changes show as counts and positions.
void printInputChanges(const InputState& before, const InputState& after, const ScannerWiring& wiring,
                       uint32_t timeMs, TextOut& out);

// The scanner's diagnostic counters, one line each: label = prefix + name, padded to labelWidth.
void printScannerDiagnostics(const InputDiagnostics& diagnostics, const char* prefix, int labelWidth, TextOut& out);
