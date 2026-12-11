#include "scanner_task.h"

#include <driver/gpio.h>
#include <esp_timer.h>
#include <freertos/task.h>
#include <soc/gpio_struct.h>

#include "hw_pins.h"

namespace {

constexpr BaseType_t kScannerCore = 1;
constexpr uint32_t kStackBytes = 4096;
// The core's USB task is unpinned at configMAX_PRIORITIES - 1. At a lower priority it could
// preempt the scanner on core 1; at the same priority FreeRTOS runs it on core 0 instead.
constexpr UBaseType_t kPriority = configMAX_PRIORITIES - 1;

static_assert(pins::kProbeTick < 32);  // bank-0 register writes

}  // namespace

ScannerTask::ScannerTask(const ScannerWiring& wiring)
    : chain_(wiring.numModules), hardware_(chain_, mux_), scanLoop_(hardware_, wiring) {}

void ScannerTask::begin() {
    chain_.begin();
    mux_.begin();
    gpio_set_level(pins::kProbeTick, 0);
    const gpio_config_t probe{
        .pin_bit_mask = 1ULL << pins::kProbeTick,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    setupErrors_ += gpio_config(&probe) != ESP_OK;

    scanLoop_.begin();
    started_ = xTaskCreatePinnedToCore(&ScannerTask::run, "scanner", kStackBytes, this, kPriority, nullptr,
                                       kScannerCore) == pdPASS;
}

ScannerSnapshot ScannerTask::snapshot() const {
    portENTER_CRITICAL(&lock_);
    const ScannerSnapshot copy = published_;
    portEXIT_CRITICAL(&lock_);
    return copy;
}

void ScannerTask::run(void* self) {
    static_cast<ScannerTask*>(self)->loop();
}

// Never blocks or yields: core 1 belongs to the scanner (FIRMWARE_PLAN.md §3). The task watchdog
// doesn't watch core 1's idle task.
void ScannerTask::loop() {
    for (;;) {
        if (scanLoop_.poll()) {
            portENTER_CRITICAL(&lock_);
            published_ = scanLoop_.snapshot();
            portEXIT_CRITICAL(&lock_);
        }
    }
}

Micros ScannerTask::Hardware::now() const {
    return Micros{esp_timer_get_time()};
}

void ScannerTask::Hardware::tickStarted() {
    probeHigh_ = !probeHigh_;
    if (probeHigh_) {
        GPIO.out_w1ts = 1u << pins::kProbeTick;
    } else {
        GPIO.out_w1tc = 1u << pins::kProbeTick;
    }
}
