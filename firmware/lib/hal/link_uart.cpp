#include "link_uart.h"

#include <algorithm>
#include <chrono>

#include <driver/gpio.h>
#include <driver/uart.h>

#include "hw_pins.h"

namespace {

constexpr uart_port_t kPort = UART_NUM_1;

// The driver's receive ring: at least 10 ms of the line's full rate, for a late loop pass.
constexpr int kRxBufferSize = 1024;
// No driver transmit buffer: uart_tx_chars writes straight into the 128-byte hardware FIFO.
constexpr int kTxBufferSize = 0;
constexpr int kEventQueueLength = 32;

}  // namespace

void LinkUart::begin() {
    uart_config_t config{};
    config.baud_rate = static_cast<int>(kLinkBaud);
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_APB;

    const auto failed = [this](esp_err_t result) {
        if (result != ESP_OK) {
            ++stats_.setupErrors;
            return true;
        }
        return false;
    };
    if (failed(uart_driver_install(kPort, kRxBufferSize, kTxBufferSize, kEventQueueLength, &events_, 0)) ||
        failed(uart_param_config(kPort, &config)) ||
        failed(uart_set_pin(kPort, pins::kLinkTx, pins::kLinkRx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE)) ||
        // An unplugged cable reads idle instead of noise.
        failed(gpio_set_pull_mode(pins::kLinkRx, GPIO_PULLUP_ONLY))) {
        return;
    }
    installed_ = true;
}

void LinkUart::send(std::span<const uint8_t> frame) {
    if (!installed_) {
        return;
    }
    if (sent_ < sendingLength_ || frame.size() > sending_.size()) {
        ++stats_.txDropped;
        return;
    }
    std::copy(frame.begin(), frame.end(), sending_.begin());
    sendingLength_ = frame.size();
    sent_ = 0;
    ++stats_.txFrames;
    continueSending();
}

void LinkUart::continueSending() {
    if (sent_ >= sendingLength_) {
        return;
    }
    // Takes the driver's TX mutex, which nothing else ever holds; returns at once with what fitted.
    const int written = uart_tx_chars(kPort, reinterpret_cast<const char*>(sending_.data() + sent_),
                                      static_cast<uint32_t>(sendingLength_ - sent_));
    if (written > 0) {
        sent_ += static_cast<std::size_t>(written);
    }
}

std::span<const uint8_t> LinkUart::receive() {
    if (!installed_) {
        return {};
    }
    std::size_t buffered = 0;
    if (uart_get_buffered_data_len(kPort, &buffered) != ESP_OK || buffered == 0) {
        return {};
    }
    const int read = uart_read_bytes(kPort, received_.data(),
                                     static_cast<uint32_t>(std::min(buffered, received_.size())), 0);
    if (read <= 0) {
        return {};
    }
    stats_.rxBytes += static_cast<uint32_t>(read);
    return std::span<const uint8_t>(received_.data(), static_cast<std::size_t>(read));
}

void LinkUart::countLineErrors() {
    if (!installed_) {
        return;
    }
    // The receiver resyncs at the next delimiter by itself, so nothing is flushed.
    uart_event_t event{};
    for (int i = 0; i < kMaxEventsPerPoll && xQueueReceive(events_, &event, 0) == pdTRUE; ++i) {
        switch (event.type) {
            case UART_FRAME_ERR: ++stats_.frameErrors; break;
            case UART_FIFO_OVF:
            case UART_BUFFER_FULL: ++stats_.overflows; break;
            case UART_BREAK: ++stats_.breaks; break;
            default: break;  // data arrived, or events this configuration never raises
        }
    }
}

void LinkUart::updateFrameRate(Micros now) {
    const uint32_t frames = receiver_.stats().frames;
    if (!rateWindowStart_) {
        rateWindowStart_ = now;
        framesAtWindowStart_ = frames;
    } else if (now - *rateWindowStart_ >= std::chrono::seconds{1}) {
        framesLastSecond_ = frames - framesAtWindowStart_;
        rateWindowStart_ = now;
        framesAtWindowStart_ = frames;
    }
}
