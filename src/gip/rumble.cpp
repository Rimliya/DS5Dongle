// SPDX-License-Identifier: MIT
// MS-GIPUSB 3.1.5.6.1 Direct Motor Command. Only core 0 touches this state.
// The four channels can be replaced independently, with one shared deadline.
#include "rumble.h"
#include "mode.h"
#include "bt.h"
#include "btstack_run_loop.h"
#include "config.h"
#include "utils.h"
#include <algorithm>
#include <cstring>

extern uint8_t reportSeqCounter;

namespace gip::rumble {
namespace {
using Levels = std::array<uint8_t, 4>; // left impulse, right impulse, heavy, light
constexpr uint32_t idle = UINT32_MAX;
struct Channel {
    uint32_t start, total;
    uint16_t period, delay;
    uint8_t level;

    void set(uint32_t now, uint8_t value, uint8_t duration, uint8_t wait, uint8_t repeat) {
        start = now;
        delay = uint16_t(wait * 10);
        period = uint16_t(delay + duration * 10);
        total = uint32_t(period) * (repeat + 1u);
        level = std::min<uint8_t>(100, value);
    }

    uint8_t sample(uint32_t now, uint32_t &next) {
        const uint32_t elapsed = now - start;
        if (elapsed >= total) level = 0;
        if (!level) return 0;
        if (!delay) {
            next = std::min(next, total - elapsed);
            return level;
        }
        // Use absolute elapsed time. A late timer skips missed edges instead
        // of stretching the effect, replaying pulses or accumulating drift.
        const auto phase = elapsed % period;
        const bool waiting = phase < delay;
        next = std::min(next, (waiting ? delay : period) - phase);
        return waiting ? 0 : level;
    }
};

Channel channels[4];
Levels sent{};
btstack_timer_source_t timer{};
bool armed, enhanced, refresh;
uint16_t fw, commands, writes;
uint8_t failures, retries;
std::array<uint8_t, 8> last{}; // last nonzero effect, retained after stop

void disarm() {
    if (armed) btstack_run_loop_remove_timer(&timer);
    armed = false;
}

// DualSense has adaptive triggers, not Xbox impulse motors. Use vibration
// only, all ten travel zones, 1..8 amplitude steps. Never apply a hard stop.
void impulse(uint8_t (&out)[11], uint8_t percent) {
    if (!percent) {
        out[0] = 0x05;
        return;
    }
    out[0] = 0x26;
    out[1] = 0xff;
    out[2] = 0x03;
    const uint32_t code = (percent * 8u - 1u) / 100u;
    const uint32_t zones = code * 0x09249249u;
    for (unsigned i = 0; i != 4; ++i) out[3 + i] = uint8_t(zones >> (8 * i));
    out[9] = 30; // Hz, fixed local approximation, GIP supplies strength only
}

void motors(SetStateData &state, const Levels &levels) {
    state.UseRumbleNotHaptics = levels[2] || levels[3];
    state.EnableImprovedRumbleEmulation = enhanced;
    state.EnableRumbleEmulation = !enhanced;
    const auto amplitude = [](uint8_t percent) {
        const uint8_t full = uint8_t((percent * 255u + 50) / 100u);
        return enhanced ? full : uint8_t(full / 2);
    };
    state.RumbleEmulationLeft = amplitude(levels[2]);
    state.RumbleEmulationRight = amplitude(levels[3]);
}

bool write(const Levels &target, bool force) {
    SetStateData state{};
    motors(state, target);
    if (force || sent[0] != target[0]) {
        state.AllowLeftTriggerFFB = 1;
        impulse(state.LeftTriggerFFB, target[0]);
    }
    if (force || sent[1] != target[1]) {
        state.AllowRightTriggerFFB = 1;
        impulse(state.RightTriggerFFB, target[1]);
    }
    if ((target[0] || target[1]) && get_config().trigger_reduce) {
        state.AllowMotorPowerLevel = 1;
        state.TriggerMotorPowerReduction = get_config().trigger_reduce;
    }
    // Use the same 0x31/0x10 output format and shared sequence as the
    // native HID path. bt_write adds HIDP framing, CRC and queues the copy.
    uint8_t packet[78] = {0x31, uint8_t(reportSeqCounter << 4), 0x10};
    static_assert(sizeof(state) == 63);
    std::memcpy(packet + 3, &state, sizeof(state));
    if (!bt_write(packet, sizeof(packet))) return false;
    reportSeqCounter = (reportSeqCounter + 1) & 15;
    ++writes;
    sent = target;
    return true;
}

void service(uint32_t now);
void schedule(uint32_t next) {
    disarm();
    if (next == idle) return;
    btstack_run_loop_set_timer_handler(&timer, [](btstack_timer_source_t *) {
        armed = false;
        service(tusb_time_millis_api());
    });
    armed = true;
    btstack_run_loop_set_timer(&timer, next);
    btstack_run_loop_add_timer(&timer);
}

void service(uint32_t now) {
    disarm();
    Levels target{};
    uint32_t next = idle;
    for (unsigned i = 0; i < target.size(); ++i) target[i] = channels[i].sample(now, next);
    if (refresh || target != sent) {
        if (!bt_is_connected()) {
            disconnected();
            return;
        }
        const bool force = refresh;
        refresh = false;
        if (!write(target, force)) {
            ++failures;
            refresh = force;
            // Retry only the latest unexpired state. A full queue must
            // not leave a motor running indefinitely after a stop.
            if (++retries <= 8) next = std::min<uint32_t>(next, 4);
            else if (target == Levels{}) {
                bt_discard_pending_output();
                refresh = false;
                if (!write(target, true)) ++failures;
            }
        } else if (!refresh) {
            retries = 0;
        }
    }
    // l2cap_request_can_send_now_event may call send_failed inline.
    if (!armed) schedule(next);
}
} // namespace

void send_failed() {
    ++failures;
    refresh = true;
    if (++retries <= 8) schedule(4);
}

void controller(uint16_t firmware, bool edge) {
    fw = firmware;
    enhanced = edge || fw >= 0x0224;
}

void reset_counters() {
    commands = writes = failures = 0;
    last = {};
}

void command(const uint8_t *p, uint32_t now) {
    if (p[0] || (p[1] & 0xf0) || m2::phase != m2::Phase::Xbox || !tud_ready() || !bt_is_connected()) return;
    ++commands;
    if (!p[6]) {
        cancel(); // duration zero cancels every motor regardless of mask
        return;
    }
    for (unsigned i = 0; i != 4; ++i) {
        if (!(p[1] & (8u >> i))) continue;
        if (p[2 + i]) std::memcpy(last.data(), p + 1, last.size());
        channels[i].set(now, p[2 + i], p[6], p[7], p[8]);
    }
    retries = 0;
    service(now);
}

void cancel() {
    disarm();
    for (auto &channel : channels) channel = {};
    retries = 0;
    if (refresh || sent != Levels{}) service(tusb_time_millis_api());
}

void end_visit() {
    // Never let a delayed retry overwrite a native host effect. At this
    // point the drain window has elapsed and the GIP driver is gone.
    disarm();
    if (refresh || sent != Levels{}) {
        bt_discard_pending_output();
        if (bt_is_connected() && !write({}, true)) ++failures;
    }
    disarm();
    refresh = false;
    sent = {};
    retries = 0;
}

void disconnected() {
    disarm();
    for (auto &channel : channels) channel = {};
    sent = {};
    refresh = false;
    retries = 0;
    controller(0, false);
}

// LED and mute updates also carry actuator-selection flags. Preserve any
// running main motors on those updates without sending an extra packet.
void overlay(SetStateData &state) {
    if (sent[2] || sent[3]) motors(state, sent);
}

std::array<uint8_t, 20> diagnostics() {
    return {uint8_t(commands), uint8_t(commands >> 8), uint8_t(writes), uint8_t(writes >> 8),
            failures, uint8_t(enhanced), uint8_t(fw), uint8_t(fw >> 8),
            last[0], last[1], last[2], last[3], last[4], last[5], last[6], last[7],
            sent[0], sent[1], sent[2], sent[3]};
}
} // namespace gip::rumble
