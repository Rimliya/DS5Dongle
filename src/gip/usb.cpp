// SPDX-License-Identifier: MIT
// Windows USB only. No HID, Xbox 360 XUSB, WinUSB or authentication interface.
#include "gip_usb.h"
#include "tusb.h"
#include "device/usbd_pvt.h"
#ifdef DS5_GIP_M2
#include "mode.h"
#include "rumble.h"
#include "profiles.h"
#endif
#include <cstring>

namespace {
#ifdef DS5_GIP_M2
constexpr uint16_t revision = 0x0102;
constexpr const char *product = "Pico 2 W GIP M2";
#else
constexpr uint16_t revision = 0x0101;
constexpr const char *product = "Pico 2 W GIP M1 R2";
#endif
constexpr uint8_t port = BOARD_TUD_RHPORT;
constexpr uint8_t ep_out = 0x01, ep_in = 0x81;
constexpr uint8_t os_request = 0x90;
constexpr tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200, .bDeviceClass = 0xff, .bDeviceSubClass = 0x47, .bDeviceProtocol = 0xd0,
    .bMaxPacketSize0 = 64, .idVendor = gip::vid, .idProduct = gip::pid,
    .bcdDevice = revision, .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3,
    .bNumConfigurations = 1,
};
constexpr uint8_t config[] = {
    9, TUSB_DESC_CONFIGURATION, 32,0, 1,1,0, 0x80,250, // bus powered, no remote wake
    9, TUSB_DESC_INTERFACE, 0,0,2, 0xff,0x47,0xd0,0,
    7, TUSB_DESC_ENDPOINT, ep_out, TUSB_XFER_INTERRUPT, 64,0, gip::interval_ms,
    7, TUSB_DESC_ENDPOINT, ep_in,  TUSB_XFER_INTERRUPT, 64,0, gip::interval_ms,
};
static_assert(sizeof(config) == config[2]);
constexpr uint16_t os_string[] = {0x0312, 'M','S','F','T','1','0','0', os_request};
constexpr uint8_t compatible_id[40] = {
    40,0,0,0, 0,1, 4,0, 1, 0,0,0,0,0,0,0,
    0,1, 'X','G','I','P','1','0',0,0,
};
char serial[33];
uint32_t device_id;
gip::Session session;
gip::Report latest;
alignas(4) gip::Packet tx, rx;
uint8_t in_length;
bool opened, out_armed;
uint16_t pad_reports;
bool pad_present;
uint8_t usb_errors;

std::array<uint8_t, 20> snapshot() {
    std::array<uint8_t, 20> bytes{};
    const auto trace = session.diagnostics();
    static_assert(trace.size() == 16);
    std::memcpy(bytes.data(), trace.data(), trace.size());
    bytes[16] = uint8_t(pad_reports);
    bytes[17] = uint8_t(pad_reports >> 8);
    bytes[18] = uint8_t(pad_present | (out_armed << 1) | (opened << 2));
#ifdef DS5_GIP_M2
    // M2 R3. Zero upper bits still mean unavailable, as in R2.
    if (pad_present) bytes[18] |= uint8_t(m2::battery_code() << 3);
#endif
    bytes[19] = usb_errors;
    return bytes;
}

// Optional string, queried via the Windows USB hub. No extra interface,
// unsolicited packets, button data or serial numbers in the diagnostic.
const uint16_t *diagnostic_string(char kind, char version, const std::array<uint8_t, 20> &bytes) {
    static uint16_t str[43];
    size_t pos = 1;
    str[pos++] = kind;
    str[pos++] = version;
    auto append = [&](uint8_t value) {
        constexpr char digits[] = "0123456789ABCDEF";
        str[pos++] = digits[value >> 4];
        str[pos++] = digits[value & 15];
    };
    for (auto byte : bytes) append(byte);
    str[0] = uint16_t(0x0300 | sizeof(str));
    return str;
}

void reset(uint8_t) {
#ifdef DS5_GIP_M2
    gip::rumble::cancel();
    m2::set_active(false);
#endif
    opened = out_armed = false;
    in_length = 0;
    gip::schedule(0, gip::no_timer);
}

uint16_t open_interface(uint8_t rhport, const tusb_desc_interface_t *itf, uint16_t length) {
    constexpr uint16_t consumed = sizeof(config) - 9;
    if (rhport != port || opened || length < consumed || std::memcmp(itf, config + 9, consumed)) return 0;
    uint8_t out = 0, in = 0;
    if (!usbd_open_edpt_pair(port, config + 18, 2, TUSB_XFER_INTERRUPT, &out, &in)) return 0;
    opened = true;
    return consumed;
}

bool transfer(uint8_t, uint8_t ep, xfer_result_t result, uint32_t count) {
    if (!opened) return false;
#ifdef DS5_GIP_M2
    const bool was_active = session.active();
#endif
    const uint32_t now = tusb_time_millis_api();
    if (ep == ep_out) {
        out_armed = false;
        if (result == XFER_RESULT_SUCCESS && count <= rx.size()) session.receive(rx.data(), count, now);
        else ++usb_errors;
    } else if (ep == ep_in && in_length) {
        const bool success = result == XFER_RESULT_SUCCESS && count == in_length;
        session.complete(now, tx, success);
        in_length = 0;
        if (!success) {
            ++usb_errors;
            gip::schedule(now, gip::interval_ms);
            return true;
        }
    } else {
        return false;
    }
#ifdef DS5_GIP_M2
    // START can arrive together with the final metadata ACK. In that case
    // the IN completion, not the OUT request, activates the session.
    if (session.active() != was_active) m2::set_active(session.active());
#endif
    gip::service();
    return true;
}

const usbd_class_driver_t driver = {
    .name = "GIP", .init = [] { reset(port); }, .deinit = nullptr,
    .reset = reset, .open = open_interface,
    .control_xfer_cb = [](uint8_t, uint8_t, const tusb_control_request_t *) { return false; },
    .xfer_cb = transfer, .xfer_isr = nullptr, .sof = nullptr,
};
} // namespace

namespace gip {
#ifdef DS5_GIP_M2
std::array<uint8_t, 20> last_trace() { return snapshot(); }
void begin_visit() {
    rumble::reset_counters();
    session = {};
    latest = {};
    pad_present = false;
    pad_reports = 0;
    usb_errors = 0;
}
#endif

void init_identity(uint32_t random_id, const char *board_hex) {
    device_id = random_id;
    std::memcpy(serial, board_hex, 16);
    std::memcpy(serial + 16, "0000FFFB", 8);
    for (unsigned i = 0; i < 8; ++i) serial[31-i] = "0123456789ABCDEF"[(device_id >> (4*i)) & 15];
}

void DS5_FAST(submit) submit(const Report &report, bool connected) {
    pad_present = connected;
    if (connected) ++pad_reports;
    if (latest == report) return;
    latest = report; // retain across a USB reset, even if no host is listening
    if (!in_length) service();
}

// Called only for a new sample, USB event or one-shot deadline on core 0.
// There is one outstanding transfer per direction. Never modify tx in flight.
void service() {
    if (!opened || !tud_ready()) return;
    if (!out_armed) {
        out_armed = usbd_edpt_xfer(port, ep_out, rx.data(), uint16_t(rx.size()), false);
        if (!out_armed) {
            ++usb_errors;
            schedule(tusb_time_millis_api(), interval_ms);
            return;
        }
    }
    if (in_length) return;
    const uint32_t now = tusb_time_millis_api();
    const uint32_t delay = session.prepare(now, latest, tx, in_length);
    if (delay) {
        schedule(now, delay);
        return;
    }
    if (usbd_edpt_claim(port, ep_in) && usbd_edpt_xfer(port, ep_in, tx.data(), in_length, false)) return;
    // The pinned TinyUSB clears BUSY and CLAIMED when DCD submission fails.
    ++usb_errors;
    session.complete(now, tx, false);
    in_length = 0;
    schedule(now, interval_ms);
}
} // namespace gip

const usbd_class_driver_t *usbd_app_driver_get_cb(uint8_t *count) {
#ifdef DS5_GIP_M2
    if (!m2::xbox) {
        *count = 0;
        return nullptr;
    }
#endif
    *count = 1;
    return &driver;
}

void tud_umount_cb() {
#ifdef DS5_GIP_M2
    if (!m2::xbox) return;
#endif
    reset(port);
}

#ifdef DS5_GIP_M2
namespace gip {
#endif
void tud_mount_cb() {
    session.open(device_id, tusb_time_millis_api());
    gip::service();
}

void tud_suspend_cb(bool) {
#ifdef DS5_GIP_M2
    rumble::cancel();
#endif
    gip::schedule(0, gip::no_timer);
}
void tud_resume_cb() {
    session.resume();
    gip::service();
}

const uint8_t *tud_descriptor_device_cb() {
    return reinterpret_cast<const uint8_t *>(&device);
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    return index == 0 ? config : nullptr;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t) {
    static constexpr uint16_t lang[] = {0x0304, 0x0409};
    if (index == 0) return lang;
    if (index == 0xee) return os_string;
    if (index == 0xf0) return diagnostic_string('G', '2', snapshot());
#ifdef DS5_GIP_M2
    if (index == 0xf1) return diagnostic_string('R', '1', rumble::diagnostics());
    if (index == 0xf2) return diagnostic_string('P', '4', profiles::diagnostics());
#endif
    if (index > 3) return nullptr;
    static const char *const strings[] = {nullptr, "DS5Dongle-GIP", product, serial};
    static uint16_t utf16[33];
    const char *s = strings[index];
    const size_t length = std::strlen(s);
    if (length > 32) return nullptr;
    utf16[0] = uint16_t(0x0300 | (length + 1) * 2);
    for (size_t i = 0; i < length; ++i) utf16[i+1] = uint8_t(s[i]);
    return utf16;
}

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, const tusb_control_request_t *req) {
    if (stage != CONTROL_STAGE_SETUP) return true;
    if (req->bmRequestType != 0xc0 || req->bRequest != os_request ||
        req->wIndex != 4 || req->wValue != 0 || !req->wLength) return false;
    // TinyUSB truncates to wLength, including the 16-byte header-only query.
    return tud_control_xfer(rhport, req, const_cast<uint8_t *>(compatible_id), sizeof(compatible_id));
}
#ifdef DS5_GIP_M2
} // namespace gip
#endif
