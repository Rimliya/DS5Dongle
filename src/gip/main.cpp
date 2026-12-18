// SPDX-License-Identifier: MIT
// M1 is a separate single-core image. The standard firmware keeps src/main.cpp.
#include "gip_usb.h"
#include "bsp/board_api.h"
#include "bt.h"
#include "button_functions.h"
#include "config.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "pico/cyw43_arch.h"
#include "pico/rand.h"
#include "pico/unique_id.h"
#include "status_gpio.h"
#include "utils.h"
#include <cstring>

static_assert(SYS_CLOCK_KHZ == 150000 && PICO_RP2350);
static_assert(sizeof(USBGetStateData) == 63 && PICO_UNIQUE_BOARD_ID_SIZE_BYTES == 8);

#if ENABLE_BATT_LED
#include "battery_led.h"
USBGetStateData interrupt_in_data{};
#endif

static void __not_in_flash_func(on_input)(CHANNEL_TYPE channel, uint8_t *data, uint16_t len) {
    if (channel != INTERRUPT) return;
    if (!bt_is_connected()) {
        // bt.cpp sends a synthetic sample on disconnect. Its stick values
        // are slightly off center, so explicitly release every control.
        gip::submit({}, false);
        return;
    }
    gip::Report report;
    if (!gip::decode_ds5(data, len, report)) return;
    gip::submit(report);
#if ENABLE_BATT_LED
    std::memcpy(&interrupt_in_data, data + 3, sizeof(interrupt_in_data));
    battery_led_note_report();
#endif
}

int main() {
    vreg_set_voltage(VREG_VOLTAGE_DEFAULT);
    board_init();
    config_load();
    if (cyw43_arch_init()) {
        watchdog_reboot(0, 0, 0);
        return 1;
    }
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, false);
#ifdef CYW43_WL_GPIO_SMPS_PIN
    cyw43_arch_gpio_put(CYW43_WL_GPIO_SMPS_PIN, true);
#endif
#if ENABLE_BATT_LED
    battery_led_init();
#endif
    gpio_on_disconnect();
    bt_register_data_callback(on_input);
    bt_init();

    char board[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(board, sizeof(board));
    gip::init_identity(get_rand_32(), board);
    tusb_rhport_init_t dev = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL};
    if (!tusb_init(BOARD_TUD_RHPORT, &dev)) {
        watchdog_reboot(0, 0, 0);
        return 1;
    }
    board_init_after_tusb();
    watchdog_enable(1000, true);
    for (;;) {
        watchdog_update();
        cyw43_arch_poll();
        tud_task_ext(0, false);
#if ENABLE_BATT_LED
        battery_led_tick();
#endif
        button_check();
        bt_inquiring_led();
    }
}
