#include "raw_command.h"

#include <cinttypes>
#include <cstring>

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
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == 0) {
        out.print("error: no scan yet\n");
        return;
    }

    printRawChain(snapshot.chain, out);
    out.printf("tail_ok      %s\n", snapshot.chain.tailOk() ? "yes" : "no");
    out.printf("reads        %" PRIu32 "\n", snapshot.stats.ticks);
    out.printf("tail_errors  %" PRIu32 "\n", snapshot.stats.tailErrors);
    out.printf("pin_setup    %" PRIu32 "\n", scanner_.chainSetupErrors());
    if (watch) {
        last_ = snapshot.chain;
        lastSequence_ = snapshot.sequence;
        out.print("watching, Enter stops\n");
        console_->startWatch(*this);
    }
}

void RawCommand::poll(TextOut& out) {
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == lastSequence_) {
        return;
    }
    const auto timeMs = static_cast<uint32_t>(snapshot.at.count() / 1000);
    printRawChanges(last_, snapshot.chain, timeMs, out);
    last_ = snapshot.chain;
    lastSequence_ = snapshot.sequence;
}
