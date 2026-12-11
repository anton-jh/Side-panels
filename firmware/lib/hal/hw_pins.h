#pragma once

#include <driver/gpio.h>

// ESP32-S3-Zero pin map, identical on both boards. FIRMWARE_PLAN.md §1.1.
namespace pins {

// 74HC4051 address. ADDR2 also drives the four rotary transistors through R1:
// high = rotary pin 1 sunk (phase 2). FIRMWARE_PLAN.md §1.5.
constexpr gpio_num_t kAddr2 = GPIO_NUM_1;
constexpr gpio_num_t kAddr1 = GPIO_NUM_2;
constexpr gpio_num_t kAddr0 = GPIO_NUM_3;

// Shift-register chain (J3). PL is active low; the 74HC165 shifts on the rising edge of CP.
// Both go through 47 Ω series resistors (R9/R10).
constexpr gpio_num_t kSrPl = GPIO_NUM_4;
constexpr gpio_num_t kSrCp = GPIO_NUM_5;
constexpr gpio_num_t kSrQ7 = GPIO_NUM_6;

// 4051 common output, ADC1_CH6.
constexpr gpio_num_t kMuxAnalog = GPIO_NUM_7;

// Expansion header J4, spare.
constexpr gpio_num_t kAux5 = GPIO_NUM_8;
constexpr gpio_num_t kAux4 = GPIO_NUM_9;
constexpr gpio_num_t kAux3 = GPIO_NUM_10;
constexpr gpio_num_t kAux2 = GPIO_NUM_11;
constexpr gpio_num_t kAux1 = GPIO_NUM_12;
constexpr gpio_num_t kAux0 = GPIO_NUM_13;

// Timing probes for a logic analyzer, on spare J4 pins (FIRMWARE_PLAN.md §10).
constexpr gpio_num_t kProbeTick = kAux0;       // toggles at the start of every scanner tick
constexpr gpio_num_t kProbeChainRead = kAux2;  // high during each chain read
constexpr gpio_num_t kProbeAdc = kAux1;        // high during each ADC conversion

// Link UART. Same pins on both units: R2/R3 are fitted crossed on board B.
constexpr gpio_num_t kLinkTx = GPIO_NUM_43;
constexpr gpio_num_t kLinkRx = GPIO_NUM_44;

// On-module WS2812 RGB LED.
constexpr gpio_num_t kStatusLed = GPIO_NUM_21;

}  // namespace pins
