// SPDX-License-Identifier: MIT
// Included by gip_m2_test.cpp after the TinyUSB host helpers.
static Bytes transact(int op, int slot, const profiles::Profile *data=nullptr, int flags=0,
                      bool stale=false, bool confirm=true) {
    auto s=feature(0xf9);
    assert(s.size()==63 && s[2]=='P' && s[3]=='4' && s[4]==profiles::stage);
    Bytes b(63);
    b[0]='P'; b[1]='4'; b[2]=1; b[3]=uint8_t(op); b[4]=uint8_t(slot);
    if (op) std::memcpy(b.data()+5,s.data()+7,4);
    if (stale) b[5]^=1;
    if (confirm && (op==3 || op==5)) std::memcpy(b.data()+9,"SAVE",4);
    b[13]=uint8_t(flags);
    if (data) std::memcpy(b.data()+13,data,50);
    command(b);
    return feature(0xf9);
}
static profiles::Profile slot_data(int slot) {
    auto b=transact(0,slot);
    assert(!b[6] && b[5]==slot);
    profiles::Profile p;
    std::memcpy(&p,b.data()+13,50);
    return p;
}

static void radio_tests() {
    m2::RadioSample r{};
    int calls=0;
    auto ask=[&] { ++calls; return true; };
    int8_t value=-1;
    assert(!r.read(1,&value,ask) && !value && calls==1);
    assert(!r.read(100001,&value,ask) && calls==1);
    r.complete(0,100002);
    assert(r.read(100003,&value,ask) && value==0 && calls==2);
    r.complete(4,100004);
    assert(r.read(110000,&value,ask) && value==4 && calls==2);
    assert(r.read(210000,&value,ask) && calls==3);
    assert(!r.read(1210000,&value,ask) && calls==4);
    r.complete(-24,1210001);
    assert(r.read(1210002,&value,ask) && value==-24);
    r.fail();
    r.complete(35,1210003);
    assert(!r.read(1210004,&value,ask));
    r={};
    assert(!r.read(0,&value,[]{return false;}) && !r.pending);
    std::puts("PASS Classic RSSI: zero, signed dB, rate limit, single pending, timeout, failure, late reply");
}

static void profile_tests() {
    radio_tests();
    using namespace profiles;
    auto p=slot_data(0);
    assert(p==defaults().slots[0] && !erases);
    p.vibration[0]={Source::Auto,50,45,20,100};
    p.vibration[1]={Source::Light,25,60,0,50};
    assert(transact(1,0,&p,0,true)[6]==2 && slot_data(0)!=p);
    auto invalid=p;
    invalid.vibration[0].hz=0;
    assert(transact(1,0,&invalid)[6]==1 && transact(0,7)[6]==1 && transact(2,4)[6]==1);
    for (int i=0;i<37;++i) {
        auto malformed=p;
        reinterpret_cast<uint8_t *>(&malformed)[i]=255;
        assert(transact(1,0,&malformed)[6]==1);
    }
    invalid=p;
    invalid.effect[1].start=invalid.effect[1].end;
    assert(transact(1,0,&invalid)[6]==1);
    if constexpr (stage<4) {
        invalid=p;
        invalid.effect[0].kind=Kind::Weapon;
        assert(transact(1,0,&invalid)[6]==1);
    }
    if constexpr (stage==2) {
        invalid=p;
        invalid.stick[1].inner=5;
        assert(transact(1,0,&invalid)[6]==1);
        assert(transact(4,0,nullptr,1)[6]==1);
    }
    assert(transact(4,0,nullptr,4)[6]==1 && transact(5,0,nullptr,0,false,false)[6]==1);
    assert(transact(0,0,nullptr,1)[6]==1 && transact(2,1,nullptr,1)[6]==1);
    assert(transact(7,0)[6]==1 && transact(0,12)[6]==1);
    auto revision=diagnostics();
    for (int n=0;n<=64;++n) if (n!=63) {
        uint8_t bad[64]={'P','4',1,3,0};
        std::memcpy(bad+5,revision.data()+12,4);
        std::memcpy(bad+9,"SAVE",4);
        profiles::command(bad,uint16_t(n));
        assert(feature(0xf9)[6]==1);
    }
    assert(slot_data(0)==defaults().slots[0] && diagnostics()==revision && !erases);
    assert(!transact(1,0,&p)[6] && slot_data(0)==p && !erases);
    assert(!transact(1,1,&p)[6] && slot_data(1)==p && !erases);
    assert(transact(3,0,nullptr,0,false,false)[6]==1 && !erases);
    allow_write=false;
    assert(transact(3,0)[6]==3 && !erases);
    allow_write=true;
    assert(!transact(3,0)[6] && erases==1 && slot_data(8)==p && slot_data(9)!=p);
    assert(!transact(3,0)[6] && erases==1);
    assert(!transact(2,1)[6] && active()==1 && erases==1);
    init(29);
    assert(active()==0 && slot_data(0)==p && slot_data(1)==defaults().slots[1]);
    assert(!transact(4,1)[6] && !transact(5,1)[6] && erases==2);
    init(33);
    assert(active()==1);
    for (auto size : {0u,1u,50u,210u,252u,255u}) {
        program_bytes=size;
        assert(!transact(4,0)[6] && transact(5,0)[6]==3);
        init(34);
        assert(active()==1 && slot_data(0)==p);
    }
    program_bytes=256;
    assert(!transact(4,0)[6] && !transact(5,0)[6]);
    init(35);
    assert(active()==0);
    flash_memory[4096+52]^=1;
    init(36);
    assert(active()==1 && slot_data(0)==p);
    assert(!transact(2,0)[6]);
    assert(!transact(6,0)[6] && current()==p);
    const auto saves=erases;
    std::puts("PASS P4 invalid field values, lengths, reserved bytes, unsupported stage writes and no side effects");
    std::puts("PASS native F6/F9: schema, conflict, guards, RAM, boot, isolated saves, dedup, torn writes, CRC fallback");

    input();
    command({'G','I','P','2',1});
    change();
    xbox_host();
    send({5,32,1,1,0});
    get(3,8); get(32,18);
    input();
    send({9,0,1,9,0,15,0,0,80,40,80,0,0});
    assert(!motor_output.AllowLeftTriggerFFB && motor_output.RightTriggerFFB[0]==0x26);
    assert(motor_output.RightTriggerFFB[9]==60 && gip::rumble::diagnostics()[17]==10);
    gip::rumble::position(60,0,now);
    assert(motor_output.LeftTriggerFFB[9]==45 && gip::rumble::diagnostics()[16]==40);
    auto before=motor_packets;
    gip::rumble::position(49,0,now);
    assert(motor_packets==before);
    gip::rumble::position(0,0,now);
    assert(motor_output.LeftTriggerFFB[0]==5);
    gip::rumble::position(120,0,now);
    deadline(160);
    assert(motor_output.LeftTriggerFFB[0]==5 && !gip::rumble::diagnostics()[16]);
    assert(motor_output.RightTriggerFFB[0]==5 && !gip::rumble::diagnostics()[17]);
    gip::rumble::position(120,0,now);
    assert(gip::rumble::diagnostics()[16]==40);
    // Keep long-running main motors and RT alive while LT is released.
    // New host packets must not restart the retry budget indefinitely.
    const auto flush_before=flushes;
    fifo_full=true;
    gip::rumble::position(0,0,now);
    for (int i=0;i<8;++i) {
        advance(4);
        send({9,0,1,9,0,3,0,0,80,40,255,0,255});
    }
    assert(flushes==flush_before+1 && !fifo_full);
    assert(motor_output.AllowLeftTriggerFFB && motor_output.LeftTriggerFFB[0]==5);
    assert(motor_output.RightTriggerFFB[0]==0x26 && motor_output.UseRumbleNotHaptics);
    gip::rumble::position(120,0,now);
    send({9,0,2,9,0,4,0,90,0,0,10,0,0});
    assert(!gip::rumble::diagnostics()[16] && gip::rumble::diagnostics()[17]==45);
    send({9,0,3,9,0,4,0,0,0,0,10,0,0});
    assert(motor_output.RightTriggerFFB[0]==5 && !gip::rumble::diagnostics()[17]);
    send({9,0,4,9,0,3,0,0,50,70,20,0,0});
    assert(!gip::rumble::diagnostics()[16] && !gip::rumble::diagnostics()[17]);
    const auto desc=setup(0x80,6,0x3f2,0x409,255);
    assert(desc.size()==86 && desc[2]=='P' && desc[4]=='4' && diagnostics()[16]==2);
    send({9,0,5,9,0,0,0,0,0,0,0,0,0});
    assert(!pending && !motor_output.UseRumbleNotHaptics);
    hold(2000);
    change();
    native_host();
    input();
    auto stats=transact(0,4);
    assert(!stats[6] && stats[13]==stage && erases==saves);
    assert(!transact(2,2)[6]);
    std::puts("PASS compensation: double-motor padding, thresholds, timeout, partial stop under FIFO pressure, direct override, GIP diagnostics");
}

static void shortcut_tests() {
    using namespace profiles;
    auto p=slot_data(3);
    p.stick[0].x=140;
    p.motion.gate=3;
    p.map[1]=0x23;
    assert(!transact(1,3,&p)[6]);
    assert(!transact(4,0,nullptr,3)[6]);
    auto gesture=[](uint8_t pad,unsigned ms) {
        input(0xc0,pad);
        while (ms) {
            auto step=std::min(20u,ms);
            advance(step);
            input(0xc0,pad);
            ms-=step;
        }
    };
    const auto writes=erases;
    gesture(0x88,750);
    assert(active()==2 && interrupt_in_data.ButtonL3 && interrupt_in_data.ButtonTriangle);
    input();
    // Leave wake on keypress to the dedicated wake tests. Otherwise this
    // very gesture would ask the simulated sleeping host to wake up.
    const bool wake=settings.enable_wake;
    settings.enable_wake=false;
    dcd_event_bus_signal(0,DCD_EVENT_SUSPEND,false);
    tud_task_ext(0,false);
    gesture(6,750);
    assert(active()==2);
    dcd_event_bus_signal(0,DCD_EVENT_RESUME,false);
    tud_task_ext(0,false);
    settings.enable_wake=wake;
    input();
    gesture(6,600);
    assert(active()==2);
    advance(160);
    gesture(6,699);
    assert(active()==2);
    gesture(6,1);
    assert(active()==3 && !interrupt_in_data.ButtonL3 && interrupt_in_data.DPad==8);
    gesture(2,900);
    assert(active()==3);
    input();
    auto stats=transact(0,4);
    assert(stats[33]==128 && stats[39]<128);
    command({'G','I','P','2',1});
    change();
    xbox_host();
    input(0,0x28);
    send({5,32,1,1,0});
    get(3,8);
    auto first=get(32,18);
    assert(first[4]==0x20 && last_rgb==0xaa2adc);
    gesture(0x88,700);
    assert((diagnostics()[3]&4) && !(diagnostics()[3]&8));
    input();
    gesture(4,700);
    assert(active()==2 && last_rgb==0xff7e00);
    assert(!(diagnostics()[3]&4) && erases==writes);
    input();
    hold(2000);
    change();
    native_host();
    input();
    assert(!transact(4,0)[6] && last_rgb==0x7321ef);
    std::puts("PASS physical slots: debounce, gap, hold/rearm, raw vs trim, gyro pause, RGB, Xbox swap, no flash");
}

static void effect_tests() {
    using namespace profiles;
    auto p=defaults().slots[2];
    p.effect[0]={Kind::Resistance,4,6,4,0};
    p.effect[1]={Kind::Weapon,2,7,5,25};
    auto q=defaults().slots[3];
    q.effect[0]={Kind::Hair,3,7,4,0};
    q.effect[1]={Kind::Recoil,2,7,6,0};
    q.vibration[1].hz=52;
    assert(!transact(1,2,&p)[6] && !transact(1,3,&q)[6]);
    assert(!transact(2,2)[6]);
    auto squeeze=[](uint8_t left,uint8_t right) {
        uint8_t f[66]={0xa1,0x31,1,128,128,128,128,left,right,0,8};
        on_bt_data(INTERRUPT,f,sizeof(f));
        assert(f[7]==left && f[8]==right);
    };
    squeeze(100,100);
    assert(interrupt_in_data.TriggerLeft==100 && !pending);
    command({'G','I','P','2',1});
    change();
    xbox_host();
    auto before=motor_packets;
    squeeze(100,100);
    assert(motor_packets==before);
    send({5,32,1,1,0});
    get(3,8); get(32,18);
    squeeze(30,100);
    auto &l=motor_output.LeftTriggerFFB;
    auto &r=motor_output.RightTriggerFFB;
    assert(l[0]==0x21 && l[1]==0xf0 && l[2]==3 && !motor_output.AllowRightTriggerFFB);
    squeeze(80,100);
    assert(r[0]==0x25 && r[1]==0x84 && !r[2] && r[3]==4);
    before=motor_packets;
    squeeze(62,100);
    assert(motor_packets==before); // opposite gate hysteresis
    squeeze(30,100);
    assert(r[0]==5);
    squeeze(80,100);
    send({9,0,2,9,0,8,50,0,0,0,30,0,0});
    assert(l[0]==0x26); // Same amplitude as resistance, different program.
    send({9,0,3,9,0,0,0,0,0,0,0,0,0});
    assert(l[0]==5 && r[0]==5 && !pending);
    before=motor_packets;
    squeeze(80,100);
    assert(motor_packets==before);
    squeeze(0,0);
    squeeze(100,100);
    assert(l[0]==0x21 && r[0]==0x25);
    deadline(160);
    assert(l[0]==5 && r[0]==5 && !pending);
    squeeze(0,0);
    assert(profiles::select(3));
    squeeze(77,90);
    assert(interrupt_in_data.TriggerLeft==255 && l[0]==0x21 && l[1]==0xf8);
    auto rumble=[](int value) { send({9,0,4,9,0,3,0,0,uint8_t(value),0,100,0,0}); };
    rumble(50);
    assert(r[0]==0x26 && r[9]==52);
    deadline(60);
    assert(r[0]==5 && motor_output.RumbleEmulationLeft);
    rumble(70);
    assert(!motor_output.AllowRightTriggerFFB);
    rumble(0);
    rumble(70);
    assert(!motor_output.AllowRightTriggerFFB);
    advance(81);
    squeeze(77,90);
    rumble(0);
    rumble(40);
    assert(r[0]==0x26);
    squeeze(77,0);
    assert(r[0]==5);
    dcd_event_bus_signal(0,DCD_EVENT_SUSPEND,false);
    tud_task_ext(0,false);
    assert(!pending && l[0]==5 && !motor_output.UseRumbleNotHaptics);
    dcd_event_bus_signal(0,DCD_EVENT_RESUME,false);
    tud_task_ext(0,false);
    input();
    hold(2000);
    change();
    native_host();
    input();
    p=defaults().slots[2];
    assert(!transact(2,2)[6] && !transact(1,2,&p)[6]);
    std::puts("PASS M4 effects: native bypass, resistance, weapon, opposite gate, style change, stop, watchdog, hair, recoil, cooldown, suspend");
}
