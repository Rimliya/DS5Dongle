// SPDX-License-Identifier: MIT
// Real TinyUSB USBD core, simulated controller below the DCD boundary.
// No Windows driver, Pico, USB hardware or Bluetooth radio participates.
#pragma once
#ifdef DS5_GIP_M2
#include "gip/gip_usb.h"
#include "gip/mode.h"
#else
#include "gip_usb.h"
#endif
#include "tusb.h"
#include "device/dcd.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using Bytes = std::vector<uint8_t>;
static constexpr uint8_t in = 0x81, out = 1;
static uint32_t now = UINT32_MAX - 200, due;
static bool armed, stalled, fail_in, fail_out;
struct Transfer {
    bool active;
    uint8_t *data;
    uint16_t length;
};
static Transfer ep[256];
static unsigned opened;
#ifdef DS5_GIP_M2
static unsigned starts, stops;
static bool connected, fail_start;
static uint8_t intervals[256];
bool dcd_deinit(uint8_t) {
    ++stops;
    dcd_edpt_close_all(0);
    return true;
}
void dcd_disconnect(uint8_t) { connected = false; }
void dcd_connect(uint8_t) { connected = true; }
#endif

void gip::schedule(uint32_t base, uint32_t delay) {
    armed = delay != no_timer;
    due = base + delay;
}
uint32_t tusb_time_millis_api() { return now; }

bool dcd_init(uint8_t, const tusb_rhport_init_t *) {
#ifdef DS5_GIP_M2
    ++starts;
    if (fail_start) { fail_start = false; return false; }
    connected = true;
#endif
    return true;
}
void dcd_int_handler(uint8_t) {}
void dcd_int_enable(uint8_t) {}
void dcd_int_disable(uint8_t) {}
void dcd_remote_wakeup(uint8_t) { assert(false); }
void dcd_sof_enable(uint8_t, bool enable) { assert(!enable); }
void dcd_edpt_close_all(uint8_t) { for (auto &transfer : ep) transfer = {}; }
void dcd_edpt_clear_stall(uint8_t, uint8_t) { stalled = false; }
void dcd_edpt_stall(uint8_t, uint8_t) { stalled = true; }
bool dcd_edpt_iso_activate(uint8_t, const tusb_desc_endpoint_t *) { return true; }
bool dcd_edpt_iso_alloc(uint8_t, uint8_t, uint16_t) { return true; }
bool dcd_edpt_open(uint8_t, const tusb_desc_endpoint_t *desc) {
#ifdef DS5_GIP_M2
    if (!m2::xbox) {
        intervals[desc->bEndpointAddress] = desc->bInterval;
        ++opened;
        return true;
    }
#endif
    assert(desc->bEndpointAddress == in || desc->bEndpointAddress == out);
    assert(desc->bmAttributes.xfer == TUSB_XFER_INTERRUPT);
    assert(desc->wMaxPacketSize == 64 && desc->bInterval == 4);
    ++opened;
    return true;
}
bool dcd_edpt_xfer(uint8_t, uint8_t addr, uint8_t *buf, uint16_t len, bool is_isr) {
#ifdef DS5_GIP_M2
    if (!m2::xbox && addr != 0 && addr != 0x80) {
        assert(!ep[addr].active);
        ep[addr] = {true, buf, len};
        return true;
    }
#endif
    assert(!is_isr && !ep[addr].active && len <= 64);
    if (addr == in && fail_in) { fail_in = false; return false; }
    if (addr == out && fail_out) { fail_out = false; return false; }
    ep[addr] = {true, buf, len};
    return true;
}
void dcd_set_address(uint8_t, uint8_t address) {
    assert(address == 5);
    dcd_edpt_xfer(0, 0x80, nullptr, 0, false);
}

static void finish(uint8_t addr, size_t n, uint8_t result = XFER_RESULT_SUCCESS) {
    assert(ep[addr].active && n <= ep[addr].length);
    ep[addr] = {};
    dcd_event_xfer_complete(0, addr, uint32_t(n), result, false);
    tud_task_ext(0, false);
}

static Bytes setup(uint8_t flags, uint8_t request, uint16_t value, uint16_t index, uint16_t n,
                   const Bytes &payload = {}) {
    uint8_t raw[] = {flags, request, uint8_t(value), uint8_t(value>>8), uint8_t(index),
                     uint8_t(index>>8), uint8_t(n), uint8_t(n>>8)};
    stalled = false;
    dcd_event_setup_received(0, raw, false);
    tud_task_ext(0, false);
    Bytes data;
    if (stalled) return data;
    if (flags & 0x80) {
        while (ep[0x80].active) {
            auto t = ep[0x80];
            if (t.length) data.insert(data.end(), t.data, t.data + t.length);
            finish(0x80, t.length);
        }
        assert(data.size() <= n);
        finish(0, 0);
    } else {
        if (n) {
            assert(ep[0].active && payload.size() == n && ep[0].length == n);
            std::copy(payload.begin(), payload.end(), ep[0].data);
            finish(0, n);
        }
        finish(0x80, 0);
    }
    return data;
}

static Bytes peek() {
    auto t = ep[in];
    assert(t.active && t.length >= 4);
    return Bytes(t.data, t.data + t.length);
}
static Bytes get(uint8_t type, size_t len) {
    Bytes b = peek();
    if (b[0] != type || b.size() != len)
        std::fprintf(stderr, "expected command %u / %zu, got %u / %zu\n", type, len, b[0], b.size());
    assert(b[0] == type && b.size() == len && b[2]);
    finish(in, b.size());
    return b;
}
static void send(const Bytes &data) {
    assert(ep[out].active && ep[out].length >= data.size());
    std::copy(data.begin(), data.end(), ep[out].data);
    finish(out, data.size());
}
static void tick(uint32_t delay) {
    assert(armed && uint32_t(due - now) == delay);
    now = due;
    armed = false;
    gip::service();
}
static void reset_bus() {
    dcd_edpt_close_all(0);
    dcd_event_bus_reset(0, TUSB_SPEED_FULL, false);
    tud_task_ext(0, false);
    assert(!tud_mounted() && !armed);
}
static void mount() {
    opened = 0;
    setup(0, 5, 5, 0, 0);
    setup(0, 9, 1, 0, 0);
    assert(opened == 2 && tud_ready());
}
