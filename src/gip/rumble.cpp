// SPDX-License-Identifier: MIT
// MS-GIPUSB 3.1.5.6.1 Direct Motor Command. Only core 0 touches this state.
// The four channels can be replaced independently, with one shared deadline.
#include "rumble.h"
#include "mode.h"
#include "profiles.h"
#include "effects.h"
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
using Styles = std::array<profiles::Kind,2>;
Styles sent_styles{};
profiles::Actuator actuator[2];
btstack_timer_source_t timer{};
bool armed, enhanced, refresh;
uint16_t fw, commands, writes;
uint8_t failures, retries;
std::array<uint8_t, 8> last{}; // last nonzero effect, retained after stop
// A full four-channel packet with zero LT/RT often comes from XInput.
// A real impulse (including a delayed one) or a trigger-only stop takes
// ownership. Never fill the gaps in a game's own trigger envelope.
uint8_t owned, derived, last_derived;
uint8_t positions[2];
bool pressed[2];
uint32_t last_input;
bool have_input;
constexpr uint32_t stale_ms = 160;

uint8_t scale(uint8_t level, uint8_t gain) {
    return uint8_t((unsigned(level) * gain + 50u) / 100u);
}
void compensate(Levels &target, Styles &styles, uint32_t now, uint32_t &next) {
    derived = 0;
    for (unsigned side=0; side<2; ++side) {
        const auto &v = profiles::current().vibration[side];
        target[side] = scale(target[side],v.direct);
        if (owned & (1u << side)) continue;
        if constexpr (profiles::stage>=4) {
            const auto &e=profiles::current().effect[side];
            if (e.kind!=profiles::Kind::Off) {
                auto &a=actuator[side];
                if (!have_input || now-last_input>=stale_ms) a.stop();
                const bool fire=e.kind!=profiles::Kind::Recoil ||
                    a.burst(std::max(target[2],target[3]),now,next);
                if (a.gate && fire) {
                    styles[side]=e.kind;
                    target[side]=uint8_t(unsigned(e.force)*100/8);
                    next=std::min(next,stale_ms-(now-last_input));
                }
                continue; // A custom program and derived rumble never fight.
            }
        }
        if (v.source == profiles::Source::Off ||
            (v.source == profiles::Source::Auto && owned)) continue;
        // Even ungated synthetic effects require live input. A stalled
        // link must not turn a game loop into a sustained trigger buzz.
        if (!have_input || (v.press && !pressed[side]) || now-last_input>=stale_ms) continue;
        uint8_t source = std::max(target[2],target[3]);
        if (v.source == profiles::Source::Heavy) source = target[2];
        if (v.source == profiles::Source::Light) source = target[3];
        target[side] = scale(source,v.gain);
        if (target[side]) {
            derived |= uint8_t(1u << side);
            next = std::min(next,stale_ms-(now-last_input));
        }
    }
    if (derived) last_derived = derived;
}

void disarm() {
    if (armed) btstack_run_loop_remove_timer(&timer);
    armed = false;
}

// DualSense has adaptive triggers, not Xbox impulse motors. Use vibration
// only, all ten travel zones, 1..8 amplitude steps. Never apply a hard stop.
void impulse(uint8_t (&out)[11], uint8_t percent, unsigned side) {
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
    out[9] = profiles::current().vibration[side].hz;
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

bool write(const Levels &target, bool force, const Styles &styles={}) {
    SetStateData state{};
    motors(state, target);
    for (unsigned i=0;i<2;++i) {
        if (!force && sent[i]==target[i] && sent_styles[i]==styles[i]) continue;
        if (i==0) state.AllowLeftTriggerFFB=1;
        else state.AllowRightTriggerFFB=1;
        auto &out=i==0 ? state.LeftTriggerFFB : state.RightTriggerFFB;
        if constexpr (profiles::stage>=4) {
            if (styles[i]!=profiles::Kind::Off) {
                const auto &p=profiles::current();
                profiles::program_effect(out,p.effect[i],p.vibration[i].hz);
                continue;
            }
        }
        impulse(out,target[i],i);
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
    sent_styles = styles;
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
    Styles styles{};
    compensate(target,styles,now,next);
    if (refresh || target != sent || styles != sent_styles) {
        if (!bt_is_connected()) {
            disconnected();
            return;
        }
        const bool force = refresh;
        refresh = false;
        if (!write(target, force, styles)) {
            ++failures;
            refresh = force;
            // Retry only the latest unexpired state. A full queue must
            // not leave a motor running indefinitely after a stop.
            if (retries < 8) {
                ++retries;
                next = std::min<uint32_t>(next, 4);
            } else {
                // A release can be one channel of an otherwise long effect.
                // Drop stale packets, then resend the full current state.
                bool release = force || target == Levels{};
                for (unsigned i=0;i<sent.size();++i)
                    if (sent[i] && !target[i]) release = true;
                if (release) {
                    bt_discard_pending_output();
                    refresh = false;
                    if (!write(target, true, styles)) {
                        ++failures;
                        refresh = true;
                    } else if (!refresh) retries = 0;
                }
            }
        } else if (!refresh) {
            retries = 0;
        }
    } else retries = 0;
    // l2cap_request_can_send_now_event may call send_failed inline.
    if (!armed) schedule(next);
}
} // namespace

void send_failed() {
    ++failures;
    refresh = true;
    if (retries < 12) {
        ++retries;
        schedule(retries<=8 ? 4 : 40);
    }
}

void controller(uint16_t firmware, bool edge) {
    fw = firmware;
    enhanced = edge || fw >= 0x0224;
}

void reset_counters() {
    commands = writes = failures = 0;
    last = {};
    owned = derived = last_derived = 0;
    actuator[0]=actuator[1]={};
    have_input = false;
    pressed[0] = pressed[1] = false;
}

void DS5_FAST(position) position(uint8_t left, uint8_t right, uint32_t now) {
    const auto &v = profiles::current().vibration;
    const auto &fx=profiles::current().effect;
    const bool custom=profiles::stage>=4 &&
        (fx[0].kind!=profiles::Kind::Off || fx[1].kind!=profiles::Kind::Off);
    if (!custom && v[0].source == profiles::Source::Off && v[1].source == profiles::Source::Off) return;
    bool changed = !have_input || now-last_input >= stale_ms;
    last_input = now;
    have_input = true;
    positions[0] = left;
    positions[1] = right;
    for (unsigned i=0; i<2; ++i) {
        if (custom && actuator[i].sample(fx[i],positions[i],positions[1-i])) changed=true;
        const int threshold = (v[i].press * 255 + 99) / 100;
        const bool down = positions[i] >= (pressed[i] ? std::max(1,threshold-4) : threshold);
        if (v[i].press && pressed[i] != down) changed = true;
        pressed[i] = down;
    }
    if (changed && (custom || channels[2].level || channels[3].level)) service(now);
}

void feedback(uint8_t *p) {
    p[0] = uint8_t(owned | (uint8_t(sent_styles[0])<<2) | (uint8_t(sent_styles[1])<<5));
    p[1] = uint8_t(last_derived | (derived<<2));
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
        if (i < 2 && (p[2+i] || !(p[1] & 3))) owned |= uint8_t(1u << i);
        if (p[2 + i]) std::memcpy(last.data(), p + 1, last.size());
        channels[i].set(now, p[2 + i], p[6], p[7], p[8]);
    }
    // Repeated host updates must not postpone a pending release.
    service(now);
}

void cancel() {
    disarm();
    for (auto &a : actuator) a.stop();
    owned = derived = 0;
    have_input = false;
    pressed[0] = pressed[1] = false;
    for (auto &channel : channels) channel = {};
    if (refresh || sent != Levels{}) service(tusb_time_millis_api());
    else retries = 0;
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
    sent_styles = {};
    retries = 0;
}

void disconnected() {
    disarm();
    actuator[0]=actuator[1]={};
    owned = derived = 0;
    have_input = false;
    pressed[0] = pressed[1] = false;
    for (auto &channel : channels) channel = {};
    sent = {};
    sent_styles = {};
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
