// SPDX-License-Identifier: MIT
#pragma once

#include "tusb.h"

struct USBGetStateData;
struct LightbarConfig;

// All state belongs to core 0. Descriptor selection stays fixed for the
// lifetime of a TinyUSB instance, including the final release reports.
namespace m2 {
enum class Phase : uint8_t { Native, Xbox, Requested, Draining, Detach, Detached, Attach };
extern Phase phase;
extern bool xbox;
extern bool tracking;
inline bool native() { return phase == Phase::Native; }
inline bool pending_step() {
    return phase == Phase::Requested || phase == Phase::Detach || phase == Phase::Attach;
}

void init();
void input(const uint8_t *frame, uint16_t size, USBGetStateData &state, uint64_t now_us);
void step();
void release_hid();
void on_disconnect();
void on_mount();
void set_active(bool active);
void refresh_light();
const LightbarConfig &lightbar();
uint16_t status(uint8_t *buffer, uint16_t length);
void command(const uint8_t *buffer, uint16_t length);
void saved(bool verified);
uint8_t battery_code();
} // namespace m2

// M1 exports these directly to TinyUSB. M2 routes only USB callbacks from
// the selected profile. The native class drivers and descriptors stay intact.
namespace gip {
void tud_mount_cb();
void tud_suspend_cb(bool remote_wakeup_en);
void tud_resume_cb();
const uint8_t *tud_descriptor_device_cb();
const uint8_t *tud_descriptor_configuration_cb(uint8_t index);
const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid);
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, const tusb_control_request_t *request);
} // namespace gip
