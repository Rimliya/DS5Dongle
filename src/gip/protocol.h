// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gip {

// https://pid.codes/1209/000E/ is shared, not unique. Private bench testing
// only. Replace this pair before distributing or manufacturing devices.
inline constexpr uint16_t vid = 0x1209;
inline constexpr uint16_t pid = 0x000e;
inline constexpr uint32_t no_timer = UINT32_MAX;
inline constexpr uint8_t interval_ms = 4;
using Report = std::array<uint8_t, 14>;
using Packet = std::array<uint8_t, 64>;

// Decode one complete L2CAP HID interrupt frame. Ignore mic/short/other reports.
bool decode_ds5(const uint8_t *frame, size_t size, Report &out);

// Single USB client. Caller owns the IN buffer until TinyUSB completes the
// transfer. A newer OUT request can supersede a transfer during that interval.
class Session {
public:
    void open(uint32_t random_id, uint32_t now);
    void receive(const uint8_t *data, size_t size, uint32_t now);
    // Returns delay in ms to the next event, no_timer, or 0 with a frame in tx.
    uint32_t prepare(uint32_t now, const Report &latest, Packet &tx, uint8_t &size);
    void complete(uint32_t now, const Packet &tx, bool success);
    void resume();
    bool active() const { return state_ == State::Active; }
    std::array<uint8_t, 16> diagnostics() const;

private:
    enum class State { Arrival, Metadata, WaitAck, Idle, Active, PowerDown, ResetDelay, Off };
    void command(const uint8_t *p, uint32_t now);
    void transition(State state, uint32_t deadline = 0);

    State state_ = State::Off;
    uint32_t random_id_ = 0;
    uint32_t deadline_ = 0;
    uint8_t system_seq_ = 1, input_seq_ = 1, metadata_seq_ = 0;
    uint16_t offset_ = 0, fragment_end_ = 0, window_end_ = 0;
    uint8_t pending_ = 0, fast_status_ = 0;
    bool resetting_ = false, start_after_metadata_ = false, input_required_ = true;
    Report last_{};
    std::array<uint8_t, 4> ack_{};
    struct {
        uint8_t hellos, requests, acks, accepted, completions, starts, timeouts;
        uint16_t inputs;
        std::array<uint8_t, 4> header;
    } trace_{};
};

} // namespace gip
