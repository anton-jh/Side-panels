#include "usb_console.h"

#include "usb_stack.h"

namespace {

constexpr uint8_t kConsoleCdcInterface = 0;

}  // namespace

// TinyUSB's DTR flag: set exactly while a program holds the port open. `Serial`'s own check is not
// used: it waits for esptool's DTR/RTS reset sequence, and Windows leaves RTS on when a port is
// closed, so every second open would count as "no PC" (docs/console.md).
bool usbConsolePortOpen() {
    return tud_cdc_n_connected(kConsoleCdcInterface);
}
