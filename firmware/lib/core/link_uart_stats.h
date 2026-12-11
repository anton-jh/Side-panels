#pragma once

#include <cstdint>

// Counters of the link's UART driver (lib/hal/link_uart.*, docs/link.md). Totals since boot.
struct LinkUartStats {
    uint32_t setupErrors = 0;  // driver calls that failed at boot
    uint32_t rxBytes = 0;
    uint32_t txFrames = 0;     // frames accepted for sending
    uint32_t txDropped = 0;    // frames refused because the previous one was still being sent
    // Line errors reported by the driver:
    uint32_t frameErrors = 0;  // a byte without its stop bit: wrong baud rate or a bad signal
    uint32_t overflows = 0;    // hardware FIFO overflow or receive buffer full: bytes were lost
    uint32_t breaks = 0;       // the line held low for longer than a byte

    uint32_t lineErrors() const { return frameErrors + overflows + breaks; }
};
