#include "shift_chain.h"

#include <driver/gpio.h>
#include <esp_cpu.h>
#include <esp_rom_sys.h>
#include <soc/gpio_struct.h>

#include "hw_pins.h"

namespace {

// FIRMWARE_PLAN.md §4.1: the 74HC165 needs tens of ns for each of these; 1 µs costs nothing.
// The clock is 2 MHz: slow enough for CP and PL bussed through 12 modules, fast enough that a
// read fits a scanner tick together with an ADC conversion (docs/scanner.md).
constexpr uint32_t kPlLowNs = 1000;
constexpr uint32_t kSettleNs = 1000;
constexpr uint32_t kHalfPeriodNs = 250;
// The shortest gap between two edges when a read runs late (an interrupt, a slow register access):
// the timeline then restarts from the late edge instead of catching up with short pulses.
constexpr uint32_t kMinGapNs = 100;

uint32_t nsToCycles(uint32_t ns) {
    return (ns * esp_rom_get_cpu_ticks_per_us() + 999) / 1000;
}

// Direct register access: the bank-0 registers cover GPIO0..31.
static_assert(pins::kSrPl < 32 && pins::kSrCp < 32 && pins::kSrQ7 < 32 && pins::kProbeChainRead < 32);

void setLevel(gpio_num_t pin, bool high) {
    if (high) {
        GPIO.out_w1ts = 1u << pin;
    } else {
        GPIO.out_w1tc = 1u << pin;
    }
}

bool before(uint32_t a, uint32_t b) {
    return static_cast<int32_t>(a - b) < 0;
}

// Edges at fixed times from the start of a read, so the GPIO register accesses (about 0.1 µs each)
// happen inside the waits instead of adding to them.
class EdgeTimeline {
public:
    explicit EdgeTimeline(uint32_t minGapCycles)
        : minGapCycles_(minGapCycles), next_(esp_cpu_get_cycle_count()) {}

    // Call right after an edge: waits until the next edge is due, `cycles` after the previous one
    // on the timeline, but at least the minimum gap after now.
    void waitNext(uint32_t cycles) {
        const uint32_t earliest = esp_cpu_get_cycle_count() + minGapCycles_;
        next_ += cycles;
        if (before(next_, earliest)) {
            next_ = earliest;
        }
        while (before(esp_cpu_get_cycle_count(), next_)) {
        }
    }

private:
    uint32_t minGapCycles_;
    uint32_t next_;
};

bool getLevel(gpio_num_t pin) {
    return ((GPIO.in >> pin) & 1u) != 0;
}

// Returns the number of driver calls that failed.
uint32_t configureOutput(gpio_num_t pin, bool initialLevel, gpio_drive_cap_t drive) {
    uint32_t failures = 0;
    failures += gpio_set_level(pin, initialLevel ? 1 : 0) != ESP_OK;
    const gpio_config_t config{
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    failures += gpio_config(&config) != ESP_OK;
    failures += gpio_set_drive_capability(pin, drive) != ESP_OK;
    return failures;
}

}  // namespace

void ShiftChain::begin() {
    plLowCycles_ = nsToCycles(kPlLowNs);
    settleCycles_ = nsToCycles(kSettleNs);
    halfPeriodCycles_ = nsToCycles(kHalfPeriodNs);
    minGapCycles_ = nsToCycles(kMinGapNs);

    // Weakest drive on the bussed lines: slower edges ring less, and the HC165's CP input has no
    // Schmitt trigger, so ringing could shift twice (FIRMWARE_PLAN.md §4.1).
    setupErrors_ += configureOutput(pins::kSrPl, true, GPIO_DRIVE_CAP_0);
    setupErrors_ += configureOutput(pins::kSrCp, false, GPIO_DRIVE_CAP_0);
    setupErrors_ += configureOutput(pins::kProbeChainRead, false, GPIO_DRIVE_CAP_DEFAULT);

    // Pulled down so that a missing chain reads all 0, which the tail bytes show.
    const gpio_config_t q7{
        .pin_bit_mask = 1ULL << pins::kSrQ7,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    setupErrors_ += gpio_config(&q7) != ESP_OK;
}

// PL low latches all inputs; Q7 then shows module 1's D7 (J1 pin 1). Each rising CP edge shifts
// the next bit to Q7. Q7 is sampled just before the rising edge, a full half period after the
// previous shift.
RawChain ShiftChain::read() {
    RawChain chain{numModules_};
    setLevel(pins::kProbeChainRead, true);

    EdgeTimeline timeline{minGapCycles_};
    setLevel(pins::kSrPl, false);
    timeline.waitNext(plLowCycles_);
    setLevel(pins::kSrPl, true);
    timeline.waitNext(settleCycles_);

    for (std::size_t i = 0; i < chain.numBytes(); ++i) {
        uint8_t value = 0;
        for (int bit = 0; bit < 8; ++bit) {
            value = static_cast<uint8_t>((value << 1) | (getLevel(pins::kSrQ7) ? 1 : 0));
            setLevel(pins::kSrCp, true);
            timeline.waitNext(halfPeriodCycles_);
            setLevel(pins::kSrCp, false);
            timeline.waitNext(halfPeriodCycles_);
        }
        chain.setByte(i, value);
    }

    setLevel(pins::kProbeChainRead, false);
    return chain;
}
