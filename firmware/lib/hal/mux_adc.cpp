#include "mux_adc.h"

#include <driver/gpio.h>
#include <esp_adc/adc_cali_scheme.h>
#include <soc/gpio_struct.h>

#include "hw_pins.h"

namespace {

constexpr int kDiscardedConversions = 1;
constexpr int kAveragedConversions = 4;

// 12 dB attenuation: the widest range. The S3 is only usable up to about 3.1 V there, so the top
// few percent of pot travel read as max (FIRMWARE_PLAN.md §1.6).
constexpr adc_atten_t kAttenuation = ADC_ATTEN_DB_12;
constexpr adc_bitwidth_t kBitwidth = ADC_BITWIDTH_12;
constexpr int kRawMax = 4095;
constexpr int kUncalibratedFullScaleMv = 3100;

// Direct register writes: one sets the address lines that go high, one clears the rest. The
// bank-0 registers cover GPIO0..31.
static_assert(pins::kAddr0 < 32 && pins::kAddr1 < 32 && pins::kAddr2 < 32 && pins::kProbeAdc < 32);
constexpr uint32_t kAddressMask = (1u << pins::kAddr0) | (1u << pins::kAddr1) | (1u << pins::kAddr2);

uint32_t addressBits(MuxChannel channel) {
    return ((channel.value & 0b001) ? 1u << pins::kAddr0 : 0u) | ((channel.value & 0b010) ? 1u << pins::kAddr1 : 0u) |
           ((channel.value & 0b100) ? 1u << pins::kAddr2 : 0u);
}

}  // namespace

void MuxAdc::begin() {
    GPIO.out_w1tc = kAddressMask | (1u << pins::kProbeAdc);
    const gpio_config_t outputs{
        .pin_bit_mask = (1ULL << pins::kAddr0) | (1ULL << pins::kAddr1) | (1ULL << pins::kAddr2) |
                        (1ULL << pins::kProbeAdc),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    setupErrors_ += gpio_config(&outputs) != ESP_OK;

    adc_unit_t unit{};
    adc_channel_t channel{};
    if (adc_oneshot_io_to_channel(pins::kMuxAnalog, &unit, &channel) != ESP_OK) {
        ++setupErrors_;
        return;
    }
    const adc_oneshot_unit_init_cfg_t unitConfig{
        .unit_id = unit,
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    if (adc_oneshot_new_unit(&unitConfig, &adc_) != ESP_OK) {
        ++setupErrors_;
        adc_ = nullptr;
        return;
    }
    const adc_oneshot_chan_cfg_t channelConfig{.atten = kAttenuation, .bitwidth = kBitwidth};
    setupErrors_ += adc_oneshot_config_channel(adc_, channel, &channelConfig) != ESP_OK;
    channel_ = channel;

    const adc_cali_curve_fitting_config_t caliConfig{
        .unit_id = unit,
        .chan = channel,
        .atten = kAttenuation,
        .bitwidth = kBitwidth,
    };
    if (adc_cali_create_scheme_curve_fitting(&caliConfig, &cali_) != ESP_OK) {
        ++setupErrors_;
        cali_ = nullptr;
    }
}

void MuxAdc::setChannel(MuxChannel channel) {
    const uint32_t high = addressBits(channel);
    GPIO.out_w1ts = high;
    GPIO.out_w1tc = kAddressMask & ~high;
}

uint16_t MuxAdc::readMillivolts() {
    if (adc_ == nullptr) {
        return 0;
    }
    GPIO.out_w1ts = 1u << pins::kProbeAdc;
    int raw = 0;
    for (int i = 0; i < kDiscardedConversions; ++i) {
        readErrors_ += adc_oneshot_read(adc_, channel_, &raw) != ESP_OK;
    }
    int sum = 0;
    int good = 0;
    for (int i = 0; i < kAveragedConversions; ++i) {
        if (adc_oneshot_read(adc_, channel_, &raw) == ESP_OK) {
            sum += raw;
            ++good;
        } else {
            ++readErrors_;
        }
    }
    GPIO.out_w1tc = 1u << pins::kProbeAdc;
    return good == 0 ? 0 : toMillivolts((sum + good / 2) / good);
}

uint16_t MuxAdc::toMillivolts(int raw) {
    if (cali_ != nullptr) {
        int mv = 0;
        if (adc_cali_raw_to_voltage(cali_, raw, &mv) == ESP_OK) {
            return static_cast<uint16_t>(mv < 0 ? 0 : mv);
        }
        ++readErrors_;
    }
    return static_cast<uint16_t>(raw * kUncalibratedFullScaleMv / kRawMax);
}
