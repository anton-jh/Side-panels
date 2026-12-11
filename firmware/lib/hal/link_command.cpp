#include "link_command.h"

#include <cstring>

#include <esp_timer.h>

void LinkCommand::begin(Console& console) {
    console_ = &console;
    console.add<&LinkCommand::cmdLink>("link", "link counters and the other unit; 'link watch' prints changes", *this);
}

void LinkCommand::cmdLink(CommandArgs args, TextOut& out) {
    const bool watch = args.size() == 2 && std::strcmp(args[1], "watch") == 0;
    if (args.size() != 1 && !watch) {
        out.print("usage: link\n"
                  "       link watch\n");
        return;
    }
    const Micros now{esp_timer_get_time()};
    printLinkPort(kLinkBaud, link_.status(), out);
    peer_.print(now, out);
    if (watch) {
        last_ = status(now);
        out.print("watching, Enter stops\n");
        console_->startWatch(*this);
    }
}

void LinkCommand::poll(TextOut& out) {
    const Micros now{esp_timer_get_time()};
    const LinkStatus current = status(now);
    printLinkChanges(last_, current, peer_.labelPrefix(), static_cast<uint32_t>(now.count() / 1000), out);
    last_ = current;
}

LinkStatus LinkCommand::status(Micros now) const {
    return LinkStatus{link_.status(), peer_.summary(now)};
}
