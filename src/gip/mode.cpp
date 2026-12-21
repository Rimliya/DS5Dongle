// SPDX-License-Identifier: MIT
// Switch USB profiles on the poll core. Neither a HID callback nor a BTstack
// timer may tear down TinyUSB: cyw43_arch_poll() can itself run inside EP0.
#include "mode.h"
#include "gip_usb.h"
#include "rumble.h"
#include "profiles.h"
#include "audio.h"
#include "bt.h"
#include "btstack_run_loop.h"
#include "button_remap.h"
#include "button_shortcut.h"
#include "config.h"
#include "lightbar.h"
#include "pico/rand.h"
#include "pico/unique_id.h"
#include "touchpad_mouse.h"
#include "usb.h"
#include "utils.h"
#include "wake.h"
#include <algorithm>
#include <cstring>

extern bool spk_active;
extern bool report_dirty;
extern USBGetStateData interrupt_in_data;

namespace m2 {
static_assert(sizeof(USBGetStateData) == 63 && PICO_UNIQUE_BOARD_ID_SIZE_BYTES == 8);
Phase phase = Phase::Native;
bool xbox = false;
bool tracking = false;

namespace {
constexpr uint64_t hold_us = 2'000'000;
constexpr uint64_t max_gap_us = 150'000;
constexpr uint32_t release_ms = 36, detach_ms = 300, mount_timeout_ms = 8000;
enum class Reason : uint8_t { Boot, Chord, Web, MountTimeout, UsbError };
Reason reason = Reason::Boot;
uint8_t switches, link_drops, initial_drops;
uint8_t save_attempts, save_result;
bool latched, released, timer_armed, trace_valid;
bool green;
uint64_t first_us, last_us;
btstack_timer_source_t timer{};
std::array<uint8_t, 20> trace{};

void cancel_timer() {
    if (timer_armed) btstack_run_loop_remove_timer(&timer);
    timer_armed = false;
}

void wait_for(uint32_t delay) {
    cancel_timer();
    btstack_run_loop_set_timer_handler(&timer, [](btstack_timer_source_t *) {
        timer_armed = false;
        if (phase == Phase::Draining) phase = Phase::Detach;
        else if (phase == Phase::Detached) phase = Phase::Attach;
        else if (phase == Phase::Xbox) {
            // No SET_CONFIGURATION. Do not infer success from the handshake
            // or keep trying in a loop if a host never binds the driver.
            reason = Reason::MountTimeout;
            phase = Phase::Requested;
        }
    });
    timer_armed = true;
    btstack_run_loop_set_timer(&timer, delay);
    btstack_run_loop_add_timer(&timer);
}

bool request(Reason source) {
    if ((!native() && phase != Phase::Xbox) || !bt_is_connected() || tud_suspended()) return false;
    if (native() && (usb_keyboard_only || usb_reconfiguring || !tud_ready() ||
                     host_sleep_in_progress() || wake_keyboard_busy())) return false;
    cancel_timer();
    reason = source;
    phase = Phase::Requested;
    return true;
}

void stop_native() {
    bt_discard_pending_output();
    spk_active = false;
    audio_end_session();
    // DS5 trigger effect Off (0x05), plus zero amplitude. Do not latch
    // "use rumble instead of haptics" across the return to native audio.
    SetStateData stop{};
    stop.EnableRumbleEmulation = 1;
    stop.AllowRightTriggerFFB = stop.AllowLeftTriggerFFB = 1;
    stop.RightTriggerFFB[0] = stop.LeftTriggerFFB[0] = 0x05;
    update_state(stop);
}

void attach() {
    wake_reset_usb_session();
    usb_sleep_mode = false;
    usb_keyboard_only = !xbox && !bt_is_connected() && get_config().enable_wake;
    const bool hidden = !xbox && !bt_is_connected() && !usb_keyboard_only;
    usb_reconfiguring = !hidden;
    if (xbox) {
        gip::begin_visit();
    } else if (!hidden) {
        wake_note_usb_reconnect();
    }
    phase = xbox ? Phase::Xbox : Phase::Native;
    const tusb_rhport_init_t dev{.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL};
    if (!tusb_init(BOARD_TUD_RHPORT, &dev)) {
        reason = Reason::UsbError;
        tusb_deinit(BOARD_TUD_RHPORT);
        if (xbox) {
            xbox = false;
            phase = Phase::Detached;
            wait_for(detach_ms); // one fallback, never loop or reboot the MCU
        }
        return;
    }
    ++switches;
    if (hidden) tud_disconnect();
    if (xbox) wait_for(mount_timeout_ms);
}
} // namespace

void init() {
    // One ID per boot, like R2. Keep TRNG initialization off the switch path.
    char board[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(board, sizeof(board));
    gip::init_identity(get_rand_32(), board);
    profiles::init(get_rand_32());
}

void on_mount() {
    if (phase == Phase::Xbox) {
        cancel_timer();
        usb_reconfiguring = false;
    }
}

const LightbarConfig &lightbar() {
    static constexpr LightbarConfig xbox_green{0x00, 0xc0, 0x24, 0, 0, 1};
    if (green && (profiles::options() & profiles::colors)) {
        const auto &rgb=profiles::current().rgb;
        static LightbarConfig selected;
        selected={rgb[0],rgb[1],rgb[2],0,0,1};
        return selected;
    }
    return green ? xbox_green : get_config().lightbar;
}

void set_active(bool active) {
    if (green == active) return;
    green = active;
    refresh_light();
}
void refresh_light() {
    if (!bt_is_connected()) return;
    SetStateData state{};
    apply_lightbar_color(state, lightbar());
    update_state(state);
}

void on_disconnect() {
    profiles::disconnect();
    gip::rumble::disconnected();
    ++link_drops;
    tracking = latched = false;
    if (phase == Phase::Xbox) gip::submit({}, false);
}

// Only requested by the optional status reader, on the same core as
// on_bt_data. Never poll the radio or change the GIP gamepad report.
uint8_t battery_code() {
    const auto &pad = interrupt_in_data;
    if (pad.Power == Complete) return 23;
    if (pad.Power == AbnormalVoltage) return 24;
    if (pad.Power == AbnormalTemperature) return 25;
    if (pad.Power == ChargingError) return 26;
    if (pad.PowerPercent > 10) return 31;
    if (pad.Power == Discharging) return uint8_t(1 + pad.PowerPercent);
    if (pad.Power == Charging) return uint8_t(12 + pad.PowerPercent);
    return 31;
}

// The caller has already validated the report length. Never modify the BT
// packet, which is also used for inactivity detection. Short holds and the
// individual keys remain usable. Both must be up to re-arm after a switch.
void __not_in_flash_func(input)(const uint8_t *frame, uint16_t size, USBGetStateData &state, uint64_t now_us) {
    if (size < 66 || !bt_is_connected() || frame[0] != 0xa1 || frame[1] != 0x31 || (frame[2] & 3) != 1) return;
    profiles::frame(now_us,frame+3);
    const uint8_t keys = frame[11] & 0x30;
    if (latched) {
        if (!keys) latched = tracking = false;
    } else if (keys != 0x30 || (!native() && phase != Phase::Xbox)) {
        tracking = false;
    } else {
        if (!tracking || now_us - last_us > max_gap_us) first_us = now_us;
        last_us = now_us;
        tracking = true;
        if (now_us - first_us >= hold_us) {
            latched = true;
            request(Reason::Chord);
        }
    }
    if (latched) state.ButtonCreate = state.ButtonOptions = 0;
    auto *body=reinterpret_cast<uint8_t *>(&state);
    if constexpr (profiles::stage >= 3) {
        if (native() || phase==Phase::Xbox)
            profiles::process(body,now_us,phase==Phase::Xbox);
    }
    if (phase != Phase::Xbox) return;
    gip::Report report;
    gip::encode_state(body,report);
    if constexpr (profiles::stage >= 3) profiles::map_keys(report,body);
    if (green && tud_ready()) gip::rumble::position(frame[7],frame[8],tusb_time_millis_api());
    if (latched) report[0] &= uint8_t(~0x0c);
    gip::submit(report);
}

// Re-entered only on HID completions while draining. Covers a busy gamepad
// endpoint and independently releases keyboard, consumer and mouse holds.
void release_hid() {
    if (xbox || usb_keyboard_only || !tud_ready()) return;
    if (!released && tud_hid_ready()) {
        const USBGetStateData idle{.LeftStickX = 128, .LeftStickY = 128,
            .RightStickX = 128, .RightStickY = 128, .DPad = None,
            .Touch = {.Finger = {{.NotTouching = 1}, {.NotTouching = 1}}}};
        released = tud_hid_report(1, &idle, sizeof(idle));
    }
    button_shortcut_task();
    touchpad_mouse_task();
}

void step() {
    switch (phase) {
    case Phase::Requested:
        phase = Phase::Draining;
        profiles::reset_input();
        report_dirty = false;
        button_remap_reset();
        button_shortcut_reset();
        touchpad_mouse_on_usb_suspend();
        if (xbox) {
            trace = gip::last_trace();
            trace_valid = true;
            gip::rumble::cancel();
            gip::submit({}, false);
        } else {
            initial_drops = link_drops;
            released = false;
            release_hid();
        }
        wait_for(release_ms);
        break;
    case Phase::Detach:
        // On RP2350 this disables/removes the IRQ, cancels even ISO transfers,
        // drops the pull-up and destroys the old queue and endpoint mappings.
        if (!tusb_deinit(BOARD_TUD_RHPORT)) {
            reason = Reason::UsbError;
            phase = xbox ? Phase::Xbox : Phase::Native;
            if (tud_inited()) tud_connect();
            break;
        }
        if (xbox) {
            gip::rumble::end_visit();
            set_active(false);
        } else stop_native();
        usb_reconfiguring = true;
        xbox = !xbox;
        phase = Phase::Detached;
        wait_for(detach_ms);
        break;
    case Phase::Attach:
        attach();
        break;
    default:
        break; // timers advance the other states, no clock polling
    }
}

// Native vendor Feature 0xF6, ABI 1. Existing SET subcommands 1..5 and
// all config offsets remain unchanged. No remembered mode or flash writes.
uint16_t status(uint8_t *buffer, uint16_t length) {
    const uint8_t header[] = {'G','I','P','2', 1, uint8_t(bt_is_connected()), uint8_t(phase),
        uint8_t(reason), switches, link_drops, uint8_t(trace_valid), initial_drops};
    static_assert(sizeof(header) + trace.size() == 32);
    if (length < 34) return 0;
    std::memcpy(buffer, header, sizeof(header));
    std::memcpy(buffer + sizeof(header), trace.data(), trace.size());
    buffer[32] = save_attempts;
    buffer[33] = save_result;
    if (length < 56) return 34;
    buffer[34] = 'R';
    buffer[35] = '1';
    const auto motors = gip::rumble::diagnostics();
    std::memcpy(buffer + 36, motors.data(), motors.size());
    return 56;
}

void saved(bool verified) {
    ++save_attempts;
    save_result = verified ? 1 : 2;
}

void command(const uint8_t *buffer, uint16_t length) {
    constexpr uint8_t enter[] = {'G','I','P','2',1};
    if (length < sizeof(enter) || length > 63 || !native() ||
        std::memcmp(buffer, enter, sizeof(enter)) != 0 ||
        !std::all_of(buffer + sizeof(enter), buffer + length, [](uint8_t b) { return b == 0; })) return;
    request(Reason::Web);
}
} // namespace m2
