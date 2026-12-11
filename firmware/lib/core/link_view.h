#pragma once

#include <cstdint>

#include "heartbeat_monitor.h"
#include "link_frame.h"
#include "link_uart_stats.h"
#include "remote_input.h"
#include "scan_time.h"
#include "state_sender.h"
#include "text_out.h"

// Console views of the link (docs/console.md). Unit A shows unit B with labels `b_*`, unit B shows
// unit A with labels `a_*`.

// This unit's end of the link.
struct LinkPortStatus {
    LinkUartStats uart;
    FrameReceiverStats receiver;
    uint32_t framesLastSecond = 0;  // valid frames received in the last whole second
};

// The other unit, as far as `link watch` follows it.
struct LinkPeerSummary {
    bool present = false;
    bool mismatch = false;  // another build; on unit A also other wiring
    uint32_t session = 0;   // unit A only: RemoteInput::session()
    uint32_t invalid = 0;   // valid frames that weren't a valid message
    uint32_t lost = 0;      // unit A only: gaps in seq

    bool operator==(const LinkPeerSummary&) const = default;
};

struct LinkStatus {
    LinkPortStatus port;
    LinkPeerSummary peer;
};

// The other unit's part of the `link` view and of `link watch`.
class LinkPeerView {
public:
    virtual void print(Micros now, TextOut& out) const = 0;
    virtual LinkPeerSummary summary(Micros now) const = 0;
    virtual const char* labelPrefix() const = 0;  // "b_" or "a_"

protected:
    ~LinkPeerView() = default;
};

// Unit B as seen by unit A: presence, ids, counters and unit B's diagnostics from its last state.
class UnitBLinkView final : public LinkPeerView {
public:
    explicit UnitBLinkView(const RemoteInput& remote) : remote_(remote) {}

    void print(Micros now, TextOut& out) const override;
    LinkPeerSummary summary(Micros now) const override;
    const char* labelPrefix() const override { return "b_"; }

private:
    const RemoteInput& remote_;
};

// Unit A as seen by unit B, and unit B's sender.
class UnitALinkView final : public LinkPeerView {
public:
    UnitALinkView(const HeartbeatMonitor& monitor, const StateSender& sender) : monitor_(monitor), sender_(sender) {}

    void print(Micros now, TextOut& out) const override;
    LinkPeerSummary summary(Micros now) const override;
    const char* labelPrefix() const override { return "a_"; }

private:
    const HeartbeatMonitor& monitor_;
    const StateSender& sender_;
};

// The port's counters: baud, link_setup, rx_*, uart_*, tx_*.
void printLinkPort(uint32_t baud, const LinkPortStatus& port, TextOut& out);

// One line per change, each starting with the time: an error counter that went up
// ("12345 ms  rx_crc  3 -> 5"), the other unit appearing or leaving ("... b_present yes"), a mismatch
// starting or ending, a new session, invalid or lost frames. Totals and rates are left out.
void printLinkChanges(const LinkStatus& before, const LinkStatus& after, const char* peerPrefix, uint32_t timeMs,
                      TextOut& out);
