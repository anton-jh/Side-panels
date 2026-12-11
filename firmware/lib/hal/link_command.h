#pragma once

#include "command_table.h"
#include "console.h"
#include "link_uart.h"
#include "link_view.h"
#include "text_out.h"

// The console `link` command: the link's counters and the other unit as this unit sees it; `link
// watch` prints error counters that go up and the other unit's changes until Enter (docs/console.md).
class LinkCommand final : public ConsoleWatch {
public:
    LinkCommand(const LinkUart& link, const LinkPeerView& peer) : link_(link), peer_(peer) {}

    void begin(Console& console);

    void poll(TextOut& out) override;

private:
    void cmdLink(CommandArgs args, TextOut& out);
    LinkStatus status(Micros now) const;

    const LinkUart& link_;
    const LinkPeerView& peer_;
    Console* console_ = nullptr;
    LinkStatus last_;
};
