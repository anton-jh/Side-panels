#include "raw_command.h"

#include <cinttypes>
#include <cstring>

#include <esp_timer.h>

#include "raw_chain_view.h"

void RawCommand::begin(Console& console) {
    console_ = &console;
    console.add<&RawCommand::cmdRaw>("raw", "raw chain levels; 'raw watch' prints changes", *this);
}

void RawCommand::cmdRaw(CommandArgs args, TextOut& out) {
    const bool watch = args.size() == 2 && std::strcmp(args[1], "watch") == 0;
    if (args.size() != 1 && !watch) {
        out.print("usage: raw\n"
                  "       raw watch\n");
        return;
    }

    last_ = read();
    printRawChain(last_, out);
    out.printf("tail_ok      %s\n", last_.tailOk() ? "yes" : "no");
    out.printf("reads        %" PRIu32 "\n", reads_);
    out.printf("tail_errors  %" PRIu32 "\n", tailErrors_);
    out.printf("pin_setup    %" PRIu32 "\n", chain_.setupErrorCount());
    if (watch) {
        out.print("watching, Enter stops\n");
        console_->startWatch(*this);
    }
}

void RawCommand::poll(TextOut& out) {
    const RawChain now = read();
    const auto timeMs = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    printRawChanges(last_, now, timeMs, out);
    last_ = now;
}

RawChain RawCommand::read() {
    const RawChain chain = chain_.read();
    ++reads_;
    if (!chain.tailOk()) {
        ++tailErrors_;
    }
    return chain;
}
