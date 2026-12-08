#pragma once

#include <chrono>
#include <cstdint>

// Time in lib/core: microseconds since boot, for both points in time and durations.
// lib/core never reads the clock; the caller passes the current time in (esp_timer on the ESP32).
using Micros = std::chrono::microseconds;

// 64 bits never wrap in practice, so "stable since" checks stay valid after any idle time.
static_assert(sizeof(Micros::rep) >= sizeof(int64_t));
