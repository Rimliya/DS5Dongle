// SPDX-License-Identifier: MIT
#include "gip_host.h"

static void enumeration() {
    gip::init_identity(0x12345678, "0123456789ABCDEF");
    tusb_rhport_init_t dev = {.role=TUSB_ROLE_DEVICE, .speed=TUSB_SPEED_FULL};
    assert(tusb_init(0, &dev));
    reset_bus();
    auto device = setup(0x80, 6, 0x100, 0, 18);
    assert(device == Bytes({18,1,0,2,0xff,0x47,0xd0,64,9,0x12,14,0,1,1,1,2,3,1}));
    auto cfg = setup(0x80, 6, 0x200, 0, 255);
    assert(cfg == Bytes({9,2,32,0,1,1,0,0x80,250, 9,4,0,0,2,0xff,0x47,0xd0,0,
                         7,5,1,3,64,0,4, 7,5,0x81,3,64,0,4}));
    assert(setup(0x80,6,0x300,0,255) == Bytes({4,3,9,4}));
    for (int i = 1; i <= 3; ++i) {
        const auto s = setup(0x80,6,0x300+i,0x409,255);
        assert(s.size() > 2 && s[0] == s.size() && s[1] == 3);
        if (i == 3) {
            assert(s.size() == 66);
            for (int j = 0; j < 32; ++j)
                assert(s[2+2*j] == "0123456789ABCDEF0000FFFB12345678"[j] && !s[3+2*j]);
        }
    }
    auto os = setup(0x80,6,0x3ee,0,255);
    assert(os == Bytes({18,3,'M',0,'S',0,'F',0,'T',0,'1',0,'0',0,'0',0,0x90,0}));
    auto header = setup(0xc0,0x90,0,4,16);
    auto full = setup(0xc0,0x90,0,4,255);
    assert(header.size() == 16 && full.size() == 40 && std::equal(header.begin(), header.end(), full.begin()));
    assert(full[0] == 40 && full[5] == 1 && full[6] == 4 && full[8] == 1 && full[16] == 0 && full[17] == 1);
    assert(!std::memcmp(full.data()+18, "XGIP10\0", 8));
    assert(setup(0x80,6,0x600,0,10).empty() && stalled); // no high-speed qualifier
    assert(setup(0xc0,0x90,0,5,40).empty() && stalled);
    assert(setup(0xc1,0x90,0,4,40).empty() && stalled);
    assert(setup(0xc0,0x20,0,4,40).empty() && stalled);
    assert(setup(0x80,6,0x304,0x409,255).empty() && stalled);
    mount();
    assert(ep[out].active);
    auto hi = get(2, 32);
    assert(hi == Bytes({2,32,1,28,0x78,0x56,0x34,0x12,0xfb,0xff,0,0,9,0x12,14,0,
                        1,0,1,0,0,0,0,0,1,0,1,0,1,0,1,0}));
    tick(500); // crosses uint32_t rollover
    assert(get(2,32)[2] == 2);
    std::puts("PASS TinyUSB EP0, MS OS 1.0, interrupt pair, Hello retry and clock rollover");
}

static Bytes ack(uint8_t seq, uint16_t n) {
    const uint16_t left = 194 - n;
    return {1,32,seq,9,0,4,32,uint8_t(n),uint8_t(n>>8),0,0,uint8_t(left),uint8_t(left>>8)};
}

static void metadata() {
    send({4,32,2,0});
    assert(get(4,64)[1] == 0xf0);
    send(ack(3,58)); // stale sequence
    send(ack(2,176)); // beyond what was sent
    auto invalid = ack(2,58);
    invalid[9] = 1; // 32-bit offset, would look valid if truncated
    send(invalid);
    invalid = ack(2,58);
    invalid[6] = 33; // a different client
    send(invalid);
    send({5,32,2,1,0}); // incomplete metadata
    assert(!ep[in].active);
    tick(1000);
    get(2,32);
    send({4,32,3,0});
    send({4,32,4,0}); // newer request supersedes an in-flight IN
    assert(get(4,64)[2] == 3);
    Bytes descriptor;
    for (int i = 0; i < 4; ++i) {
        const size_t len = i == 3 ? 20 : 58;
        auto part = get(4, len + 6);
        assert(part[2] == 4 && part[1] == (i == 0 ? 0xf0 : i == 3 ? 0xb0 : 0xa0));
        assert((part[3] & 127) == len);
        const size_t pos = (part[3] & 128) ? part[5] : (part[4] & 127) + (part[5] << 7);
        assert(pos == (i ? descriptor.size() : 194));
        descriptor.insert(descriptor.end(), part.begin()+6, part.end());
        if (part[1] & 16) {
            assert(!ep[in].active);
            send(ack(4, uint16_t(descriptor.size())));
        }
    }
    assert(get(4,6) == Bytes({4,0xa0,4,0,0xc2,1}));
    assert(!ep[in].active && !armed);
    assert(descriptor.size() == 194 && descriptor[14] == descriptor.size());
    const auto block = descriptor.data() + descriptor[0];
    assert(block[0] == 131 && block[block[2]] == 1 && block[block[2]+1] == 1 && block[block[2]+3] == 1);
    assert(block[block[6]] == 4 && block[block[8]] == 3);
    assert(!std::memcmp(block+block[10]+3, "Windows.Xbox.Input.Gamepad", 26));
    assert(block[block[12]] == 4);
    const uint8_t pc_usb[] = {0x77,0xce,0x34,0x7a,0xe2,0x7d,0xc6,0x45,
                              0x8c,0xa4,0,0x42,0xc0,0x8b,0xd9,0x4a};
    assert(!std::memcmp(block+block[12]+1+3*16,pc_usb,sizeof(pc_usb)));
    const auto messages = block + block[0];
    assert(messages[0] == 2 && messages[3] == 0x20 && messages[4] == 14 && messages[8] == 0x10);
    assert(messages[26] == 9 && messages[27] == 9 && messages[31] == 8);
    std::puts("PASS metadata timeout, replacement, ACK bounds, reassembly, gamepad schema");
}

static void metadata_flow_control() {
    send({4,32,5,0});
    send(ack(5,58)); // OUT processed before the corresponding IN callback
    assert(get(4,64)[1] == 0xf0);
    now += 61; // delayed transfer prompts an extra ACME on the next fragment
    assert(get(4,64)[1] == 0xa0);
    assert(get(4,64)[1] == 0xb0);
    auto partial = ack(5,116); // resend from the last contiguous offset
    partial[11] = 13;
    send(partial);
    auto bounded = get(4,19);
    assert(bounded[1] == 0xb0 && bounded[5] == 116);
    auto extra = ack(5,129);
    extra[12] = 1; // receiver has more room than the remaining data
    send(extra);
    auto middle = get(4,64);
    assert(middle[1] == 0xa0 && middle[4] == 0x81 && middle[5] == 1);
    auto last = get(4,13);
    assert(last[1] == 0xb0 && last[4] == 0xbb && last[5] == 1);
    auto combined = ack(5,194);
    combined.insert(combined.end(), {5,32,6,1,0});
    send(combined);
    send(ack(5,174)); // late duplicate while completion is in flight
    assert(get(4,6) == Bytes({4,0xa0,5,0,0xc2,1}));
    assert(get(3,8)[4] == 0x80);
    get(32,18);
    send({5,32,7,1,1});
    reset_bus();
    mount();
    get(2,32);
    std::puts("PASS early ACK, slow bus, partial retransmit, buffer capacity and combined final ACK + START");
}

static void input_and_power() {
    for (const auto &invalid : {Bytes{5,32,1}, Bytes{5,32,2,2,0}, Bytes{5,33,1,1,0},
                                Bytes{5,0,1,1,0}, Bytes{5,32,0,1,0}, Bytes{5,0xf0,1,1,0,0},
                                Bytes{6,0x30,4,2,1,0}, Bytes{0x1e,0x30,1,1,0}}) {
        send(invalid);
        assert(!ep[in].active && ep[out].active);
    }
    gip::Report sample{};
    sample[0] = 16;
    gip::submit(sample);
    assert(!ep[in].active);
    send({5,32,1,1,0, 10,32,2,3,0,1,16, 9,0,3,9,0,15,0,0,0,0,255,0,0});
    assert(get(3,8)[4] == 0x80);
    auto first = peek();
    assert(first[2] == 1 && first[4] == 16);
    sample[0] = 32;
    gip::submit(sample);
    sample[0] = 64;
    gip::submit(sample);
    assert(get(32,18) == first); // unchanged in-flight buffer
    assert(get(32,18)[4] == 64);
    gip::submit(sample);
    assert(!ep[in].active);
    for (int i = 0; i < 10; ++i) { tick(1000); get(3,8); }
    tick(20000);
    get(3,8);
    fail_in = true;
    gip::submit({});
    assert(!ep[in].active);
    tick(4);
    auto release = peek();
    assert(release[2] == 3 && std::all_of(release.begin()+4, release.end(), [](auto x){ return !x; }));
    finish(in,0,XFER_RESULT_FAILED);
    tick(4);
    assert(get(32,18) == release);
    for (int i = 0; i < 260; ++i) {
        sample[0] = (i % 2) ? 16 : 32;
        gip::submit(sample);
        assert(get(32,18)[2] == (i+3) % 255 + 1);
    }
    dcd_event_bus_signal(0,DCD_EVENT_SUSPEND,false);
    tud_task_ext(0,false);
    assert(tud_suspended() && !armed);
    gip::submit({});
    assert(!ep[in].active);
    dcd_event_bus_signal(0,DCD_EVENT_RESUME,false);
    tud_task_ext(0,false);
    assert(get(32,18)[4] == 0);
    send({5,32,2,1,1});
    gip::submit(sample);
    assert(!ep[in].active && !armed);
    send({5,32,3,1,7});
    assert(get(3,8)[4] == 0);
    send({5,32,4,1,1}); // STOP before reset delay expires
    send({5,32,5,1,0});
    assert(!ep[in].active);
    tick(500);
    assert(get(2,32)[2] == 1);
    fail_out = true;
    send({5,0x30,4,1,0}); // cached START, OUT rearm failure and ACME
    tick(4);
    assert(get(1,13) == Bytes({1,32,4,9,0,5,32,1,0,0,0,0,0}));
    get(3,8);
    assert(get(32,18)[4] == sample[0]);
    send({5,32,5,1,4});
    assert(!get(3,8)[4] && !ep[in].active && !armed);
    reset_bus();
    mount();
    assert(get(2,32)[2] == 1);
    send({5,32,6,15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0});
    get(3,8);
    assert(get(32,18)[2] == 1);
    setup(0,9,0,0,0);
    assert(!armed && !tud_mounted());
    std::puts("PASS cached START, coalescing, input, retries, sequences, status, suspend, stop, reset and remount");
}

static void mapping() {
    std::array<uint8_t, 80> bt{0xa1,0x31,1,128,128,128,128,0,0,0,8};
    gip::Report r{};
    auto convert = [&]{ return gip::decode_ds5(bt.data(),bt.size(),r); };
    assert(convert() && r == gip::Report{});
    for (unsigned n = 0; n < 66; ++n) assert(!gip::decode_ds5(bt.data(),n,r));
    bt[2] = 3; assert(!convert());
    bt[2] = 0x91; bt[1] = 1; assert(!convert());
    bt[1] = 0x31;
    const uint8_t directions[] = {1,9,8,10,2,6,4,5,0,0,0,0,0,0,0,0};
    for (unsigned i = 0; i < 16; ++i) {
        bt[10] = uint8_t(i);
        assert(convert() && r[1] == directions[i]);
    }
    const uint8_t faces[] = {64,16,32,128};
    for (int i = 0; i < 4; ++i) {
        bt[10] = uint8_t(8 | (16 << i));
        assert(convert() && r[0] == faces[i]);
    }
    bt[10] = 8;
    const unsigned buttons[] = {0x1000,0x2000,0,0,8,4,0x4000,0x8000};
    for (int i = 0; i < 8; ++i) {
        bt[11] = uint8_t(1 << i);
        assert(convert() && (r[0] | (unsigned(r[1])<<8)) == buttons[i]);
    }
    bt[11] = 0;
    auto word = [&](int i){ return r[i] | (r[i+1] << 8); };
    int x = -32769, y = 32768, t = -1;
    for (int i = 0; i < 256; ++i) {
        std::fill_n(bt.begin()+3, 6, uint8_t(i));
        assert(convert() && word(2) == word(4) && word(6) == word(10) && word(8) == word(12));
        assert(int16_t(word(6)) >= x && int16_t(word(8)) <= y && word(2) > t);
        x = int16_t(word(6)); y = int16_t(word(8)); t = word(2);
        if (!i) assert(x == -32768 && y == 32767 && !t);
        if (i == 127 || i == 128) assert(!x && !y);
    }
    assert(x == 32767 && y == -32768 && t == 1023);
    std::puts("PASS DS5 framing, digital controls, all 256 steps of each stick and trigger");
}

static std::array<uint8_t,20> snapshot() {
    const auto d = setup(0x80,6,0x3f0,0x409,255);
    assert(d.size() == 86 && d[0] == 86 && d[1] == 3 && d[2] == 'G' && d[4] == '2');
    auto digit = [&](size_t pos) {
        assert(d[pos+1] == 0);
        if (d[pos] >= '0' && d[pos] <= '9') return d[pos]-'0';
        assert(d[pos] >= 'A' && d[pos] <= 'F');
        return d[pos]-'A'+10;
    };
    std::array<uint8_t,20> bytes{};
    for (size_t i=0; i<bytes.size(); ++i)
        bytes[i] = uint8_t(digit(6+4*i)*16 + digit(8+4*i));
    return bytes;
}

static void pc_startup() {
    reset_bus();
    mount();
    gip::submit({},false);
    get(2,32);
    send({4,32,0,0}); // older zero-sequence request
    assert(get(4,64)[2] == 1);
    auto wait = snapshot();
    assert(wait[0] == 2 && wait[2] == 1 && wait[3] == 1 && wait[11] == 58);
    tick(1000);
    get(2,32);
    send({4,32,1,0});
    assert(get(4,64)[2] == 1);
    send({1,32,1,9,0,4,32,58,0,0,0,136,0});
    assert(get(4,64)[5] == 58);
    assert(get(4,64)[5] == 116);
    assert(get(4,26)[4] == 0xae);
    send({1,32,1,9,0,4,32,194,0,0,0,0,0});
    assert(get(4,6) == Bytes({4,0xa0,1,0,0xc2,1}));
    auto idle = snapshot();
    assert(idle[0] == 3 && idle[4] == 2 && idle[5] == 194 && idle[6] == 1 && idle[8] == 1);
    assert(!ep[in].active);
    send({5,32,2,1,0});
    get(3,8);
    auto neutral = peek();
    const auto pending = snapshot();
    assert(pending[1] == 32 && pending[7] == 1 && pending[9] == 0);
    assert(pending[12] == 5 && pending[13] == 32 && pending[14] == 2 && pending[15] == 1);
    assert(get(32,18) == neutral);
    gip::submit({16});
    assert(get(32,18)[4] == 16);
    auto active = snapshot();
    assert(active[0] == 4 && active[9] == 2 && (active[18] & 7) == 7);
    gip::submit({},false);
    get(32,18);
    assert(snapshot()[18] == 6);
    std::puts("PASS PC USB profile, zero request fallback, retry, ACK 58/194, START, live EP0 trace");
}

static void sustained_input() {
    // Simulated time only. Change the DS5 state while each IN is outstanding.
    reset_bus();
    mount();
    get(2,32);
    std::array<uint8_t, 79> bt{0xa1,0x31,1,128,128,128,128,0,0,0,0x28};
    auto submit = [&] {
        gip::Report r{};
        assert(gip::decode_ds5(bt.data(), bt.size(), r));
        gip::submit(r);
        return r;
    };
    auto latest = submit();
    send({5,32,1,1,0});
    int reports = 0, statuses = 0;
    for (int i = 0; i < 15000; ++i) {
        const auto frame = peek();
        if (frame[0] == 32) {
            assert(frame.size() == 18 && frame[2] == reports % 255 + 1);
            assert(std::equal(latest.begin(), latest.end(), frame.begin()+4));
            ++reports;
        } else {
            assert(frame[0] == 3 && frame.size() == 8 && frame[4] == 0x80);
            ++statuses;
        }
        now += 4;
        if (armed && int32_t(now - due) >= 0) { armed = false; gip::service(); }
        bt[3] = uint8_t(i);
        bt[7] = uint8_t(255-i);
        latest = submit();
        assert(frame == peek());
        finish(in,frame.size());
    }
    assert(statuses == 13 && reports == 15000 - statuses);
    gip::submit({}); // disconnect while a held button report is queued
    assert(get(32,18)[4] == 0x10);
    auto release = get(32,18);
    assert(std::all_of(release.begin()+4, release.end(), [](auto b){return b == 0;}));
    assert(!ep[in].active);
    reset_bus();
    std::puts("PASS simulated 60 s / 15000 IN slots: 14987 gamepad, 13 status, release after busy IN");
}

int main() {
    mapping();
    enumeration();
    metadata();
    metadata_flow_control();
    input_and_power();
    pc_startup();
    sustained_input();
}
