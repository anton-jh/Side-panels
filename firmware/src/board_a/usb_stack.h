#pragma once

// The core's TinyUSB headers, which don't build under our strict warnings (missing field
// initializers in tusb.h). Their warnings don't count (docs/build.md), so they are silenced here only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <esp32-hal-tinyusb.h>
#pragma GCC diagnostic pop
