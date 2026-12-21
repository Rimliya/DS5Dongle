// SPDX-License-Identifier: MIT
#include "gip_host.h"
#include "gip/rumble.h"
#include "gip/radio.h"
#define main firmware_main
#include "../src/main.cpp"
#undef main
using m2::Phase;

static void advance(uint32_t ms) {
    clock_us += uint64_t(ms) * 1000;
    now += ms;
}
static void deadline(uint32_t ms) {
    assert(pending && pending->delay == ms);
    advance(ms);
    auto *timer = pending;
    pending = nullptr;
    timer->fire(timer);
}
static void input(uint8_t keys = 0, uint8_t face = 8, uint8_t flags = 1) {
    uint8_t report[66] = {0xa1,0x31,flags,128,128,128,128};
    report[10] = face;
    report[11] = keys;
    on_bt_data(INTERRUPT, report, sizeof(report));
    assert(report[11] == keys);
}
static void hold(unsigned ms) {
    input(0x30);
    while (ms) {
        uint32_t dt = std::min(20u, ms);
        advance(dt);
        input(0x30);
        ms -= dt;
    }
}
static Bytes feature(uint8_t id) {
    auto b = setup(0xa1, 1, 0x300 + id, 3, 64);
    assert(!stalled && b.size() > 1 && b[0] == id);
    return Bytes(b.begin()+1, b.end());
}
static void command(Bytes payload) {
    payload.resize(63);
    payload.insert(payload.begin(), 0xf6);
    setup(0x21, 9, 0x3f6, 3, 64, payload);
    assert(!stalled);
}
static void native_host() {
    assert(m2::native() && !m2::xbox && connected && !pending && tud_inited());
    reset_bus();
    const bool edge = settings.controller_mode == 1 || (settings.controller_mode == 2 && is_dse);
    const auto device = setup(0x80,6,0x100,0,18);
    assert(device.size() == 18 && device[8] == 0x4c && device[9] == 5);
    assert((device[10] | device[11]<<8) == (edge ? 0x0df2 : 0x0ce6));
    const auto cfg = setup(0x80,6,0x200,0,600);
    assert(cfg.size() == size_t(cfg[2] + 256 * cfg[3]));
    assert(cfg[4] == (usb_keyboard_only ? 1 : settings.enable_keyboard || settings.touchpad_mouse ?
                                           6 : settings.enable_wake ? 5 : 4));
    assert(setup(0x80,6,0x3ee,0,255).empty() && stalled);
    assert(setup(0xc0,0x90,0,4,40).empty() && stalled);
    assert(!setup(0x80,6,0x0f00,0,255).empty() == bool(settings.enable_wake));
    assert(!setup(0xc0,1,0,7,255).empty() == bool(settings.enable_wake));
    opened = 0;
    setup(0,5,5,0,0);
    setup(0,9,1,0,0);
    assert(tud_ready() && !usb_reconfiguring);
    if (usb_keyboard_only) {
        assert(opened == 1 && !ep[3].active && !ep[out].active);
        return;
    }
    const auto hid = setup(0x81,6,0x2200,3,512);
    assert(!stalled && hid.size() == (edge ? 453u : 337u));
    constexpr uint8_t rate[] = {4,2,1,1};
    assert(intervals[0x84] == rate[settings.polling_rate_mode] && intervals[3] == intervals[0x84]);
    assert(ep[3].active && !ep[in].active && !ep[out].active);
    const auto state = feature(0xf6);
    assert(state.size() == 56 && !std::memcmp(state.data(),"GIP2",4) && state[4] == 1 &&
           state[34] == 'R' && state[35] == '1');
}
static void xbox_host() {
    assert(m2::phase == Phase::Xbox && m2::xbox && connected && tud_inited());
    reset_bus();
    assert(setup(0x80,6,0x100,0,18) == Bytes({18,1,0,2,0xff,0x47,0xd0,64,9,0x12,14,0,2,1,1,2,3,1}));
    const auto cfg = setup(0x80,6,0x200,0,600);
    assert(cfg.size() == 32 && cfg[4] == 1 && cfg[14] == 0xff && cfg[15] == 0x47 && cfg[16] == 0xd0);
    assert(setup(0x80,6,0xf00,0,255).empty() && stalled);
    assert(setup(0x80,6,0x3ee,0,255).size() == 18);
    const auto os = setup(0xc0,0x90,0,4,40);
    assert(os.size() == 40 && !std::memcmp(os.data()+18,"XGIP10",6));
    assert(setup(0xc0,0x20,0,7,255).empty() && stalled);
    assert(setup(0xc0,1,0,7,255).empty() && stalled);
    mount();
    assert(!pending && ep[out].active && !ep[3].active && !ep[0x84].active);
    assert(get(2,32)[2] == 1);
    assert(setup(0x80,6,0x3f0,0x409,255).size() == 86);
    assert(setup(0xa1,1,0x3f6,3,64).empty() && stalled);
    assert(wake_defer_usb_reconnect());
}
static void drain() {
    assert(m2::phase == Phase::Requested);
    m2::step();
    assert(m2::phase == Phase::Draining && tud_inited());
}
static void detach() {
    deadline(36);
    assert(m2::phase == Phase::Detach && tud_inited()); // timer never deinitializes USB
    m2::step();
    assert(!tud_inited() && !connected && !armed && m2::phase == Phase::Detached);
    tud_task_ext(0,false);
    for (const auto &t : ep) assert(!t.active);
}
static void attach() {
    deadline(300);
    assert(m2::phase == Phase::Attach && !tud_inited());
    m2::step();
}
static void change() { drain(); detach(); attach(); }
static uint8_t battery() {
    const auto s = setup(0x80,6,0x3f0,0x409,255);
    assert(s.size() == 86 && s[2] == 'G' && s[4] == '2');
    const auto nibble = [](int ch){return ch >= 'A' ? ch-'A'+10 : ch-'0';};
    return uint8_t((nibble(s[78])*16+nibble(s[80])) >> 3);
}
static void power_levels() {
    assert(battery() == 0);
    for (unsigned level = 0; level <= 15; ++level) {
        for (unsigned mode = 0; mode <= 15; ++mode) {
            uint8_t frame[66] = {0xa1,0x31,1,128,128,128,128};
            frame[10] = 8;
            frame[11] = 0x30;
            frame[55] = uint8_t((mode << 4) | level);
            on_bt_data(INTERRUPT,frame,sizeof(frame));
            auto code = battery();
            if (mode <= 1 && level <= 10) assert(code == mode*11+level+1);
            else if (mode == 2) assert(code == 23);
            else if (mode == 10 || mode == 11) assert(code == mode+14);
            else if (mode == 15) assert(code == 26);
            else assert(code == 31);
        }
    }
    std::puts("PASS G2 on-demand battery: all 256 power/level combinations, no extra interface");
}
static void gesture_and_audio() {
    assert(feature(0xf7).size() == 41 && feature(0xfa).size() == 55 && feature(0xfb).size() == 63);
    assert(feature(0xf8).size() == 11);
    const auto quiet = feature(0xf9);
    assert(quiet[0] == 203 && quiet[1] == 0xe0);
    // Open UAC1 isochronous speaker and microphone while gamepad IN is busy.
    setup(1, 11, 1, 1, 0);
    assert(!stalled && spk_active);
    setup(1, 11, 1, 2, 0);
    assert(!stalled && mic);
    const auto streaming = feature(0xf9);
    assert(streaming[0] == 203 && streaming[1] == 0xe3);
    input(0x10);
    advance(2100);
    input(0x10);
    assert(interrupt_in_data.ButtonCreate && !m2::tracking);
    input(0x20);
    assert(interrupt_in_data.ButtonOptions && !m2::tracking);
    hold(1999);
    input(0);
    hold(1900);
    advance(151); // a gap cannot complete the previous hold
    input(0x30);
    input(0x30, 8, 3); // microphone payload
    assert(m2::native());
    input(0);
    hold(1999);
    interrupt_loop();
    assert(ep[0x84].active && ep[0x84].data[9] == 0x30);
    advance(1);
    input(0x30);
    drain();
    finish(0x84, 64);
    assert(ep[0x84].active && ep[0x84].data[0] == 1 && ep[0x84].data[1] == 128 &&
           ep[0x84].data[8] == 8 && ep[0x84].data[9] == 0);
    finish(0x84,64);
    assert(!ep[0x84].active);
    detach();
    assert(!spk_active && !mic && stops_audio == 1 && stops_trigger == 1 && flushes == 1);
    assert(wake_defer_usb_reconnect());
    attach();
    xbox_host();
    power_levels();
    assert(light_writes == 0);
    input(0x30,0x28);
    send({5,32,1,1,0});
    assert(last_rgb == 0x00c024 && light_writes == 1 && settings.lightbar.red == 0x73);
    get(3,8);
    auto first = get(32,18);
    assert(first[4] == 0x10 && first[5] == 0);
    hold(2500);
    input(0x10);
    hold(2200);
    assert(m2::phase == Phase::Xbox && light_writes == 1); // both keys must come up
    input(0);
    while (ep[in].active) {
        if (peek()[0] == 3) get(3,8); // slow host owes status
        else get(32,18);
    }
    input(0x01);
    assert(peek()[5] == 0x10);
    link = false;
    m2::on_disconnect();
    assert(battery() == 0);
    input(0);
    get(32,18);
    assert(get(32,18)[5] == 0);
    assert(connected && tud_ready() && !m2::tracking);
    link = true;
    assert(m2::lightbar().green == 0xc0);
    input(0);
    hold(2000);
    drain();
    assert(get(32,18)[4] == 0x0c);
    if (peek()[0] == 3) get(3,8);
    auto zero = get(32,18);
    assert(std::all_of(zero.begin()+4,zero.end(),[](uint8_t v){return v==0;}));
    detach();
    assert(last_rgb == 0x7321ef && light_writes == 2);
    attach();
    native_host();
    const auto status = feature(0xf6);
    assert(status[5] && status[8] == 2 && status[9] == 1 && status[10] && !status[11]);
    assert(status[12] == 4 && status[19] == 1 && status[31] == 0);
    input(0x30);
    assert(!interrupt_in_data.ButtonOptions && !interrupt_in_data.ButtonCreate);
    input(0);
    assert(!m2::tracking);
    assert(flash_saves == 0);
    std::puts("PASS raw gesture, hold/gap/re-arm, UAC alt 1, busy HID/GIP release, BT drop, START green, restore and trace");
}
static void web_and_recovery() {
    command({0x47});
    command({'G','I','P','2',1,1});
    command({'G','I','P','2',2});
    assert(m2::native());
    command({2});
    assert(feature(0xf6)[32] == 1 && feature(0xf6)[33] == 1);
    flash_ok = false;
    command({2});
    assert(feature(0xf6)[32] == 2 && feature(0xf6)[33] == 2);
    command({'G','I','P','2',1});
    change();
    deadline(8000); // no SET_CONFIGURATION
    change();
    native_host();
    assert(feature(0xf6)[7] == 3 && feature(0xf6)[12] == 7);
    command({'G','I','P','2',1});
    fail_start = true;
    change();
    assert(!tud_inited() && !connected);
    attach();
    native_host();
    assert(feature(0xf6)[7] == 4);
    std::puts("PASS HID command guard, flash verification result, missing mount and DCD init fallback");
}
static void repetition() {
    for (unsigned round=0; round<64; ++round) {
        command({'G','I','P','2',1});
        change();
        xbox_host();
        send({5,32,1,1,0});
        get(3,8);
        get(32,18);
        assert(last_rgb == 0x00c024);
        input();
        hold(2000);
        change();
        settings.enable_wake = (round >> 2) & 1;
        settings.enable_keyboard = (round >> 3) & 1;
        settings.touchpad_mouse = (round >> 4) & 1;
        settings.polling_rate_mode = round & 3;
        settings.controller_mode = 2;
        is_dse = round >= 32;
        native_host();
        input();
        interrupt_loop();
        assert(ep[0x84].active);
        finish(0x84,64);
        interrupt_loop();
        assert(ep[0x84].active == (settings.polling_rate_mode != 3));
    }
    assert(flash_saves == 2 && starts == stops+1);
    std::puts("PASS 64 DS5/Edge round trips, 4/2/1/1 ms HID intervals, dirty-only, wake/keyboard/mouse permutations");
}
static void motors() {
    command({'G','I','P','2',1});
    change();
    xbox_host();
    auto direct = [](uint8_t mask, uint8_t lt, uint8_t rt, uint8_t l, uint8_t r,
                     uint8_t duration, uint8_t delay = 0, uint8_t repeat = 0) {
        send({9,0,1,9,0,mask,lt,rt,l,r,duration,delay,repeat});
    };
    direct(3,0,0,50,100,10);
    assert(!motor_packets && !pending); // no commands accepted before START
    send({5,32,1,1,0});
    get(3,8);
    get(32,18);
    direct(0xff,0,0,100,50,10);
    send({9,0,1,9,1,3,0,0,90,90,1,0,0});
    send({9,0,1,8,0,3,0,0,90,90,1,0});
    assert(!motor_packets && !pending);
    now = UINT32_MAX - 39;
    gip::rumble::controller(0x0223,false);
    direct(3,0,0,100,50,10);
    assert(motor_packets == 1 && motor_output.UseRumbleNotHaptics && motor_output.EnableRumbleEmulation);
    assert(motor_output.RumbleEmulationLeft == 127 && motor_output.RumbleEmulationRight == 64);
    assert(!motor_output.AllowLeftTriggerFFB && !motor_output.AllowRightTriggerFFB);
    deadline(100);
    assert(!pending && motor_packets == 2 && !motor_output.UseRumbleNotHaptics);
    gip::rumble::controller(0x0224,false);
    direct(3,0,0,100,50,10,2,1);
    assert(motor_packets == 2);
    deadline(20);
    assert(motor_packets == 3 && motor_output.EnableImprovedRumbleEmulation);
    assert(motor_output.RumbleEmulationLeft == 255 && motor_output.RumbleEmulationRight == 128);
    deadline(100);
    assert(!motor_output.UseRumbleNotHaptics);
    deadline(20);
    assert(motor_output.RumbleEmulationLeft == 255);
    deadline(100);
    assert(!pending && !motor_output.RumbleEmulationLeft);
    direct(2,0,0,33,0,20);
    direct(1,0,0,0,255,10);
    assert(motor_output.RumbleEmulationLeft == 84 && motor_output.RumbleEmulationRight == 255);
    deadline(100);
    assert(motor_output.RumbleEmulationLeft == 84 && !motor_output.RumbleEmulationRight);
    direct(12,1,100,0,0,255,0,255);
    assert(motor_output.AllowLeftTriggerFFB && motor_output.AllowRightTriggerFFB);
    assert(motor_output.LeftTriggerFFB[0] == 0x26 && motor_output.LeftTriggerFFB[3] == 0);
    assert(motor_output.RightTriggerFFB[1] == 0xff && motor_output.RightTriggerFFB[2] == 3);
    assert(motor_output.RightTriggerFFB[3] == 0xff && motor_output.RightTriggerFFB[6] == 0x3f);
    assert(motor_output.RightTriggerFFB[9] == 30 && motor_output.RumbleEmulationLeft == 84);
    SetStateData led{};
    led.AllowLedColor = 1;
    gip::rumble::overlay(led);
    assert(led.AllowLedColor && led.RumbleEmulationLeft == 84);
    deadline(100);
    assert(pending && !motor_output.RumbleEmulationLeft && !motor_output.AllowLeftTriggerFFB);
    direct(0,0,0,90,90,0);
    assert(!pending && motor_output.LeftTriggerFFB[0] == 5 && motor_output.RightTriggerFFB[0] == 5);
    direct(3,0,0,30,30,255,0,255);
    const auto count = motor_packets;
    direct(3,0,0,30,30,255,0,255);
    assert(pending && pending->delay == 652800 && motor_packets == count);
    send({5,32,4,1,5}); // focus loss
    assert(!pending && !motor_output.UseRumbleNotHaptics);
    fifo_full = true;
    direct(3,0,0,20,30,2);
    assert(pending && !motor_output.UseRumbleNotHaptics);
    fifo_full = false;
    deadline(4);
    assert(motor_output.RumbleEmulationLeft == 51);
    deadline(16);
    assert(!pending && !motor_output.UseRumbleNotHaptics);
    // Failed L2CAP transmission of the last stop forces both trigger
    // resets too, even though the FIFO had accepted it.
    gip::rumble::send_failed();
    deadline(4);
    assert(!pending && !motor_output.UseRumbleNotHaptics);
    assert(motor_output.AllowLeftTriggerFFB && motor_output.LeftTriggerFFB[0] == 5);
    direct(15,50,50,40,40,3);
    fifo_full = true;
    deadline(30);
    for (int i = 0; i != 7; ++i) deadline(4);
    fifo_full = false;
    deadline(4);
    assert(!pending && !motor_output.UseRumbleNotHaptics && motor_output.RightTriggerFFB[0] == 5);
    direct(3,0,0,40,40,10);
    dcd_event_bus_signal(0,DCD_EVENT_SUSPEND,false);
    tud_task_ext(0,false);
    assert(!pending && !motor_output.UseRumbleNotHaptics);
    dcd_event_bus_signal(0,DCD_EVENT_RESUME,false);
    tud_task_ext(0,false);
    direct(3,0,0,50,50,30);
    link = false;
    m2::on_disconnect();
    assert(!pending && gip::rumble::diagnostics()[18] == 0);
    link = true;
    gip::rumble::controller(0,true);
    direct(3,0,0,50,50,255);
    assert(motor_output.EnableImprovedRumbleEmulation);
    auto diag = setup(0x80,6,0x3f1,0x409,255);
    assert(diag.size() == 86 && diag[2] == 'R' && diag[4] == '1');
    input();
    hold(2000);
    change();
    assert(!motor_output.UseRumbleNotHaptics && !pending);
    native_host();
    const auto status = feature(0xf6);
    assert(status[36] > 10 && status[38] == motor_packets && status[40] == 10 && !status[54]);
    assert(status[44] == 3 && status[47] == 50); // last active effect preserved
    std::puts("PASS GIP 0x09: 4 motors, firmware scaling, masks, quantization, timing/wrap, FIFO retry, cancel and diagnostics");
}

static void wake_handoff() {
    assert(settings.enable_wake);
    dcd_event_bus_signal(0, DCD_EVENT_SUSPEND, false);
    tud_task_ext(0, false);
    assert(tud_suspended());
    m2::command(reinterpret_cast<const uint8_t *>("GIP2\x01"),5);
    assert(m2::native());
    dcd_event_bus_signal(0, DCD_EVENT_RESUME, false);
    tud_task_ext(0, false);
    assert(!tud_suspended());
    input();
    command({'G','I','P','2',1});
    change();
    xbox_host();
    send({5,32,1,1,0});
    get(3,8);
    get(32,18);
    send({5,32,2,1,1});
    assert(last_rgb == 0x7321ef);
    send({5,32,3,1,0});
    assert(last_rgb == 0x00c024);
    hold(2000);
    drain();
    detach();
    link = false;
    m2::on_disconnect();
    wake_on_bt_disconnect();
    attach();
    assert(usb_keyboard_only && !usb_sleep_mode);
    native_host();
    advance(7500);
    wake_task();
    assert(tud_ready() && !link && m2::native());
    std::puts("PASS native suspend guard, STOP/START, BT loss mid-switch and wake keyboard handoff");
}
#include "profile_cases.h"
// Optional test-only pipe used by the .NET integration checks. Every transfer
// goes through TinyUSB, including the report ID on the control endpoint.
static int bridge() {
    std::puts("P4READY");
    char line[540];
    while (std::fgets(line,sizeof(line),stdin)) {
        if (line[0]=='Q') return 0;
        if (line[0]=='S') {
            Bytes b;
            for (int i=0;i<63;++i) {
                unsigned x;
                assert(std::sscanf(line+1+2*i,"%2x",&x)==1);
                b.push_back(uint8_t(x));
            }
            command(b);
            std::puts("OK");
        } else if (line[0]=='G') {
            advance(5);
            input();
            for (auto v : feature(0xf9)) std::printf("%02X",unsigned(v));
            std::puts("");
        } else if (line[0]=='X') {
            if (m2::native()) {
                command({'G','I','P','2',1});
                change();
                xbox_host();
                input();
                send({5,32,1,1,0});
                get(3,8); get(32,18);
            }
            for (auto v : setup(0x80,6,0x3f2,0x409,255)) std::printf("%02X",unsigned(v));
            std::puts("");
        } else if (line[0]=='N') {
            assert(m2::xbox);
            hold(2000);
            change();
            native_host();
            input();
            std::puts("OK");
        } else if (line[0]=='D' || line[0]=='L') {
            // Carry the two physical flash pages across stage executables.
            assert(line[1]=='0' || line[1]=='1');
            auto *page=flash_memory.data()+4096*(1+line[1]-'0');
            if (line[0]=='D') {
                for (int i=0;i<256;++i) std::printf("%02X",unsigned(page[i]));
                std::puts("");
            } else {
                assert(std::strlen(line)>=514);
                for (int i=0;i<256;++i) {
                    unsigned x;
                    assert(std::sscanf(line+2+2*i,"%2x",&x)==1);
                    page[i]=uint8_t(x);
                }
                std::puts("OK");
            }
        } else if (line[0]=='B') {
            profiles::init(0x55abcdefu);
            std::puts("OK");
        } else return 2;
    }
    return 0;
}
int main(int argc, char **argv) {
    std::setbuf(stdout, nullptr);
    clock_us = (uint64_t(UINT32_MAX)-500) * 1000;
    settings.config_version = 5;
    settings.polling_rate_mode = 3;
    settings.lightbar = {0x73,0x21,0xef,0,1,1};
    for (uint8_t i=0; i<28; ++i) bindings.button_remap[i] = i;
    for (auto &s : bindings.shortcuts) s.trigger_a = s.trigger_b = 255;
    std::memset(bindings.touchpad_remap, Disable, 8);
    std::memset(bindings.stick_remap, Disable, 8);
    wake_init();
    m2::init();
    const tusb_rhport_init_t dev{.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL};
    assert(tusb_init(0, &dev));
    native_host();
    if (argc==2 && !std::strcmp(argv[1],"--bridge")) return bridge();
    gesture_and_audio();
    web_and_recovery();
    repetition();
    motors();
    profile_tests();
    if constexpr (profiles::stage>=3) shortcut_tests();
    if constexpr (profiles::stage>=4) effect_tests();
    wake_handoff();
}
