// SPDX-License-Identifier: MIT
#include "gip_usb.h"
#include "btstack_run_loop.h"

// Reuse the existing BTstack poll loop for USB protocol deadlines. Changing
// input at 250 Hz must not create or reschedule a timer on every report.
void gip::schedule(uint32_t now, uint32_t delay) {
    static btstack_timer_source_t timer{};
    static bool armed = false;
    static uint32_t deadline;
    if (armed) {
        if (delay != no_timer && deadline == now + delay) return;
        btstack_run_loop_remove_timer(&timer);
        armed = false;
    }
    if (delay == no_timer) return;
    deadline = now + delay;
    armed = true;
    btstack_run_loop_set_timer_handler(&timer, [](btstack_timer_source_t *) {
        armed = false;
        service();
    });
    btstack_run_loop_set_timer(&timer, delay);
    btstack_run_loop_add_timer(&timer);
}
