#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "link_frame.h"
#include "link_uart_stats.h"
#include "link_view.h"
#include "scan_time.h"

// 1 Mbaud: the UART clock (APB, 80 MHz) divides to it exactly. The worst case is about 64 kB/s of
// the ~100 kB/s it carries (docs/link.md).
constexpr uint32_t kLinkBaud = 1'000'000;

// The link's UART: UART1 on TX GPIO43 / RX GPIO44 on both units (R2/R3 are crossed on board B),
// through the ESP-IDF driver, plus the frame receiver. Never blocks, allocates only in begin(), and
// does bounded work per poll(). Call everything from the same task (Arduino's loop task, core 0).
// docs/link.md.
class LinkUart {
public:
    // Installs the driver (the UART interrupt runs on the calling core). Call once from setup().
    // Failed driver calls are counted; the link then stays silent.
    void begin();

    // Queues one complete frame and starts sending it. Refused and counted while the previous frame
    // is still going out: a frame is sent whole or not at all.
    void send(std::span<const uint8_t> frame);

    // Keeps the frame being sent going, reads at most kMaxBytesPerPoll received bytes and calls
    // onFrame(const Frame&) for each valid frame, then counts the driver's line errors.
    template <typename OnFrame>
    void poll(Micros now, OnFrame&& onFrame) {
        continueSending();
        for (const uint8_t byte : receive()) {
            if (const std::optional<Frame> frame = receiver_.feed(byte)) {
                onFrame(*frame);
            }
        }
        countLineErrors();
        updateFrameRate(now);
    }

    LinkPortStatus status() const { return {stats_, receiver_.stats(), framesLastSecond_}; }

    // Everything that went wrong on the receiving side: frame receiver errors plus line errors.
    uint32_t rxErrors() const { return receiver_.stats().errors() + stats_.lineErrors(); }

private:
    // 1 ms of loop at the line's full rate is 100 bytes.
    static constexpr std::size_t kMaxBytesPerPoll = 256;
    static constexpr int kMaxEventsPerPoll = 32;

    void continueSending();
    std::span<const uint8_t> receive();
    void countLineErrors();
    void updateFrameRate(Micros now);

    bool installed_ = false;
    QueueHandle_t events_ = nullptr;
    FrameBuffer sending_{};
    std::size_t sendingLength_ = 0;
    std::size_t sent_ = 0;
    std::array<uint8_t, kMaxBytesPerPoll> received_{};
    FrameReceiver receiver_;
    LinkUartStats stats_;
    std::optional<Micros> rateWindowStart_;
    uint32_t framesAtWindowStart_ = 0;
    uint32_t framesLastSecond_ = 0;
};
