#include "link_view.h"

#include <array>
#include <cinttypes>
#include <optional>

#include "inputs_view.h"

namespace {

constexpr int kLabelWidth = 18;

struct PortCounter {
    const char* label;
    uint32_t (*value)(const LinkPortStatus&);
    bool watched;  // printed by `link watch` when it changes
};

constexpr std::array<PortCounter, 14> kPortCounters{{
    {"link_setup", [](const LinkPortStatus& p) { return p.uart.setupErrors; }, true},
    {"rx_bytes", [](const LinkPortStatus& p) { return p.uart.rxBytes; }, false},
    {"rx_frames", [](const LinkPortStatus& p) { return p.receiver.frames; }, false},
    {"rx_frames_s", [](const LinkPortStatus& p) { return p.framesLastSecond; }, false},
    {"rx_cobs", [](const LinkPortStatus& p) { return p.receiver.cobsErrors; }, true},
    {"rx_crc", [](const LinkPortStatus& p) { return p.receiver.crcErrors; }, true},
    {"rx_short", [](const LinkPortStatus& p) { return p.receiver.tooShort; }, true},
    {"rx_long", [](const LinkPortStatus& p) { return p.receiver.tooLong; }, true},
    {"rx_type", [](const LinkPortStatus& p) { return p.receiver.unknownType; }, true},
    {"uart_frame", [](const LinkPortStatus& p) { return p.uart.frameErrors; }, true},
    {"uart_overflow", [](const LinkPortStatus& p) { return p.uart.overflows; }, true},
    {"uart_break", [](const LinkPortStatus& p) { return p.uart.breaks; }, true},
    {"tx_frames", [](const LinkPortStatus& p) { return p.uart.txFrames; }, false},
    {"tx_dropped", [](const LinkPortStatus& p) { return p.uart.txDropped; }, true},
}};

// Milliseconds since the last valid frame, or -1 before the first one.
int64_t ageMs(std::optional<Micros> lastFrameAt, Micros now) {
    return lastFrameAt ? (now - *lastFrameAt).count() / 1000 : int64_t{-1};
}

const char* yesNo(bool value) { return value ? "yes" : "no"; }

// "0412d334 ok" / "0412d334 MISMATCH" while the other unit is present, just the id while it isn't.
void printId(const char* label, uint32_t id, bool present, bool mismatch, TextOut& out) {
    out.printf("%-*s %08" PRIx32 "%s\n", kLabelWidth, label, id, !present ? "" : mismatch ? " MISMATCH" : " ok");
}

void printChange(uint32_t timeMs, const char* prefix, const char* label, uint32_t before, uint32_t after,
                 TextOut& out) {
    out.printf("%" PRIu32 " ms  %s%s  %" PRIu32 " -> %" PRIu32 "\n", timeMs, prefix, label, before, after);
}

}  // namespace

LinkPeerSummary UnitBLinkView::summary(Micros now) const {
    return LinkPeerSummary{
        .present = remote_.present(now),
        .mismatch = remote_.wiringMismatch(now) || remote_.buildMismatch(now),
        .session = remote_.session(),
        .invalid = remote_.stats().invalidStates,
        .lost = remote_.stats().lostFrames,
    };
}

LinkPeerSummary UnitALinkView::summary(Micros now) const {
    return LinkPeerSummary{
        .present = monitor_.present(now),
        .mismatch = monitor_.buildMismatch(now),
        .session = 0,
        .invalid = monitor_.invalidHeartbeats(),
        .lost = 0,
    };
}

void printLinkPort(uint32_t baud, const LinkPortStatus& port, TextOut& out) {
    out.printf("%-*s %" PRIu32 "\n", kLabelWidth, "baud", baud);
    for (const PortCounter& counter : kPortCounters) {
        out.printf("%-*s %" PRIu32 "\n", kLabelWidth, counter.label, counter.value(port));
    }
}

void UnitBLinkView::print(Micros now, TextOut& out) const {
    const bool present = remote_.present(now);
    out.printf("%-*s %s\n", kLabelWidth, "b_present", yesNo(present));
    out.printf("%-*s %" PRId64 "\n", kLabelWidth, "b_age_ms", ageMs(remote_.lastFrameAt(), now));
    out.printf("%-*s %" PRIu32 "\n", kLabelWidth, "b_session", remote_.session());
    if (const std::optional<InputState>& last = remote_.last()) {
        out.printf("%-*s %08" PRIx32 "\n", kLabelWidth, "b_boot_id", last->bootId);
        printId("b_wiring", last->wiringHash, present, remote_.wiringMismatch(now), out);
        printId("b_build", last->buildId, present, remote_.buildMismatch(now), out);
    }
    out.printf("%-*s %" PRIu32 "\n", kLabelWidth, "b_invalid", remote_.stats().invalidStates);
    out.printf("%-*s %" PRIu32 "\n", kLabelWidth, "b_lost", remote_.stats().lostFrames);
    if (const std::optional<InputState>& last = remote_.last()) {
        printScannerDiagnostics(last->diagnostics, "b_", kLabelWidth, out);
        out.printf("%-*s %u\n", kLabelWidth, "b_link_rx_errors", last->diagnostics.linkRxErrors);
    }
}

void UnitALinkView::print(Micros now, TextOut& out) const {
    const bool present = monitor_.present(now);
    out.printf("%-*s %s\n", kLabelWidth, "a_present", yesNo(present));
    out.printf("%-*s %" PRId64 "\n", kLabelWidth, "a_age_ms", ageMs(monitor_.lastFrameAt(), now));
    if (const std::optional<Heartbeat>& last = monitor_.last()) {
        printId("a_build", last->buildId, present, monitor_.buildMismatch(now), out);
    }
    out.printf("%-*s %" PRIu32 "\n", kLabelWidth, "a_invalid", monitor_.invalidHeartbeats());
    out.printf("%-*s %" PRIu32 "\n", kLabelWidth, "states_unencodable", sender_.unencodableStates());
}

void printLinkChanges(const LinkStatus& before, const LinkStatus& after, const char* peerPrefix, uint32_t timeMs,
                      TextOut& out) {
    for (const PortCounter& counter : kPortCounters) {
        const uint32_t was = counter.value(before.port);
        const uint32_t is = counter.value(after.port);
        if (counter.watched && was != is) {
            printChange(timeMs, "", counter.label, was, is, out);
        }
    }

    const LinkPeerSummary& was = before.peer;
    const LinkPeerSummary& is = after.peer;
    if (was.present != is.present) {
        out.printf("%" PRIu32 " ms  %spresent %s\n", timeMs, peerPrefix, yesNo(is.present));
    }
    if (was.mismatch != is.mismatch) {
        out.printf("%" PRIu32 " ms  %smismatch %s\n", timeMs, peerPrefix, yesNo(is.mismatch));
    }
    if (was.session != is.session) {
        printChange(timeMs, peerPrefix, "session", was.session, is.session, out);
    }
    if (was.invalid != is.invalid) {
        printChange(timeMs, peerPrefix, "invalid", was.invalid, is.invalid, out);
    }
    if (was.lost != is.lost) {
        printChange(timeMs, peerPrefix, "lost", was.lost, is.lost, out);
    }
}
