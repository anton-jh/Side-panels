#pragma once

#include <cstddef>
#include <cstdint>

#include "byte_ring.h"
#include "text_out.h"

// Whether a PC has the console port open. Each unit passes the check that is right for its USB
// serial driver (docs/console.md).
using PortOpenCheck = bool (*)();

// The USB console (`Serial`). Never blocks: output goes into a ring and flush() moves only what
// the USB driver can take right now. Output is dropped and counted when the ring is full or no
// PC has the port open, so a unit runs normally without USB (FIRMWARE_PLAN.md §7.6).
class ConsolePort final : public TextOut {
public:
    explicit ConsolePort(PortOpenCheck portOpen) : portOpen_(portOpen) {}

    void begin();

    // Next received byte, or -1 if none is waiting.
    int read();

    // Moves queued output to the USB driver, as much as it accepts without waiting.
    void flush();

    uint32_t droppedByteCount() const { return droppedBytes_; }

private:
    // The driver buffers are small (TinyUSB CDC on A: 64 B, HWCDC on B: 256 B); this holds
    // a full command reply.
    static constexpr std::size_t kTxRingSize = 2048;

    void write(const char* data, std::size_t length) override;
    void queue(const char* data, std::size_t length);

    PortOpenCheck portOpen_;
    ByteRing<kTxRingSize> tx_;
    uint32_t droppedBytes_ = 0;
};
