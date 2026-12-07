#include "console_port.h"

#include <algorithm>

#include <Arduino.h>

void ConsolePort::begin() {
    Serial.setTxTimeoutMs(0);
    Serial.begin(115200);
}

int ConsolePort::read() {
    return Serial.available() > 0 ? Serial.read() : -1;
}

void ConsolePort::flush() {
    // `Serial` is false while no PC has the port open. The drivers would otherwise keep
    // overwriting their own buffer without reporting it.
    if (!Serial) {
        droppedBytes_ += static_cast<uint32_t>(tx_.size());
        tx_.clear();
        return;
    }
    while (!tx_.empty()) {
        const int space = Serial.availableForWrite();
        if (space <= 0) {
            return;
        }
        const auto block = tx_.front();
        const std::size_t length = std::min(block.size(), static_cast<std::size_t>(space));
        const std::size_t written =
            Serial.write(reinterpret_cast<const uint8_t*>(block.data()), length);
        tx_.pop(written);
        if (written < length) {
            return;
        }
    }
}

void ConsolePort::write(const char* data, std::size_t length) {
    // Lines end in CRLF on the wire.
    std::size_t start = 0;
    for (std::size_t i = 0; i < length; ++i) {
        if (data[i] == '\n') {
            queue(data + start, i - start);
            queue("\r\n", 2);
            start = i + 1;
        }
    }
    queue(data + start, length - start);
}

void ConsolePort::queue(const char* data, std::size_t length) {
    if (!Serial) {
        droppedBytes_ += static_cast<uint32_t>(length);
        return;
    }
    droppedBytes_ += static_cast<uint32_t>(length - tx_.push(data, length));
}
