// SPDX-License-Identifier: MIT
// Replace only the board, BTstack clock/timer, radio, persistent storage
// and audio worker in the host test. The USB stack and profile code are real.
#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include "audio.h"
#include "bt.h"
#include "button_functions.h"
#include "config.h"
#include "status_gpio.h"
#include "utils.h"

inline uint64_t clock_us = 1000;
inline bool link = true, mic, flash_ok = true;
inline unsigned stops_audio, flushes, stops_trigger, flash_saves;
inline unsigned light_writes;
inline uint32_t last_rgb;
inline Config_body settings{};
inline Button bindings{};
inline bool is_dse;
inline Config_body &get_config() { return settings; }
inline Button &get_button() { return bindings; }
inline void config_load() {}
inline bool config_save() { ++flash_saves; return flash_ok; }
inline void set_config(const uint8_t *p, uint16_t len) {
    assert(len >= sizeof(settings)); std::memcpy(&settings, p, sizeof(settings));
}
inline void set_button_remap(const uint8_t *, uint16_t) {}
inline void set_shortcut(const uint8_t *, uint16_t) {}
inline bool update_state(const SetStateData &s) {
    if (s.AllowLedColor) {
        ++light_writes;
        last_rgb = (s.LedRed << 16) | (s.LedGreen << 8) | s.LedBlue;
    }
    if (s.AllowLeftTriggerFFB && s.AllowRightTriggerFFB && s.EnableRumbleEmulation &&
        s.LeftTriggerFFB[0] == 5 && s.RightTriggerFFB[0] == 5) ++stops_trigger;
    return true;
}
inline bool bt_is_connected() { return link; }
inline void bt_discard_pending_output() { ++flushes; }
inline void bt_get_signal_strength(int8_t *rssi) { *rssi = -53; }
inline bool bt_disconnect() { link = false; return true; }
inline unsigned motor_packets;
inline bool fifo_full;
inline SetStateData motor_output{};
inline bool bt_write(const uint8_t *p, uint16_t len) {
    if (fifo_full) return false;
    assert(len == 78 && p[0] == 0x31 && p[2] == 0x10);
    assert((p[1] >> 4) == (motor_packets & 15));
    std::memcpy(&motor_output, p + 3, sizeof(motor_output));
    ++motor_packets;
    return true;
}
inline void bt_inquiring_led() {}
inline void bt_register_data_callback(bt_data_callback_t) {}
inline std::vector<uint8_t> get_feature_data_live(uint8_t, uint16_t) { return {}; }
inline std::vector<uint8_t> get_feature_data(uint8_t, uint16_t) { return {}; }
inline void set_feature_data(uint8_t, uint8_t *, uint16_t) {}
inline int bt_init() { return 0; }
inline void button_check() {}
inline void gpio_on_disconnect() {}
inline void audio_end_session() { mic = false; ++stops_audio; }
inline bool audio_mic_active() { return mic; }
inline void set_mic_active(bool active) { mic = active; }
inline void mic_add_queue(uint8_t *, uint16_t) {}
inline void set_headset(bool) {}
inline void audio_init() {}
inline void audio_loop() {}

using absolute_time_t = uint64_t;
constexpr absolute_time_t nil_time = 0;
inline uint64_t time_us_64() { return clock_us; }
inline absolute_time_t get_absolute_time() { return clock_us; }
inline uint32_t to_ms_since_boot(uint64_t when) { return uint32_t(when / 1000); }
inline bool time_reached(absolute_time_t when) { return clock_us >= when; }
inline absolute_time_t make_timeout_time_ms(uint32_t ms) { return clock_us + ms * 1000; }
inline bool is_nil_time(absolute_time_t when) { return when == nil_time; }
inline int64_t absolute_time_diff_us(absolute_time_t a, absolute_time_t b) { return int64_t(b - a); }

struct btstack_timer_source_t {
    void (*fire)(btstack_timer_source_t *);
    uint32_t delay;
};
inline btstack_timer_source_t *pending;
inline void btstack_run_loop_set_timer_handler(btstack_timer_source_t *t, void (*fn)(btstack_timer_source_t *)) { t->fire = fn; }
inline void btstack_run_loop_set_timer(btstack_timer_source_t *t, uint32_t delay) { t->delay = delay; }
inline void btstack_run_loop_add_timer(btstack_timer_source_t *t) { assert(!pending); pending = t; }
inline void btstack_run_loop_remove_timer(btstack_timer_source_t *t) { assert(pending == t); pending = nullptr; }

struct critical_section_t {};
inline void critical_section_init(critical_section_t *) {}
inline void critical_section_enter_blocking(critical_section_t *) {}
inline void critical_section_exit(critical_section_t *) {}
constexpr int PICO_UNIQUE_BOARD_ID_SIZE_BYTES = 8;
inline uint32_t get_rand_32() { return 0x12345678; }
inline void pico_get_unique_board_id_string(char *dest, size_t len) {
    assert(len == 17); std::memcpy(dest, "0123456789ABCDEF", len);
}
inline int board_usb_get_serial(uint16_t *dest, int) { *dest = 'P'; return 1; }
inline void board_init() {}
inline void tight_loop_contents() { assert(false); }
inline void board_init_after_tusb() {}
inline void vreg_set_voltage(int) {}
constexpr int VREG_VOLTAGE_DEFAULT = 0, CYW43_WL_GPIO_LED_PIN = 0;
inline void watchdog_update() {}
inline void watchdog_enable(int, bool) {}
inline void watchdog_reboot(int, int, int) { assert(false); }
inline bool watchdog_caused_reboot() { return false; }
inline void sleep_ms(int) { assert(false && "blocking wait during profile switch"); }
inline void cyw43_arch_poll() {}
inline int cyw43_arch_init() { return 0; }
inline void cyw43_arch_gpio_put(int, bool) {}
