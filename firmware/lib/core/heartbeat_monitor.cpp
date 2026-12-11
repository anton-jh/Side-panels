#include "heartbeat_monitor.h"

void HeartbeatMonitor::onFrame(const Frame& frame, Micros now) {
    const std::optional<Heartbeat> heartbeat =
        frame.type == FrameType::Heartbeat ? parseHeartbeat(frame.payload) : std::nullopt;
    if (!heartbeat) {
        ++invalidHeartbeats_;
        return;
    }
    last_ = heartbeat;
    presence_.frameReceived(now);
}
