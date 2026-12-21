// SPDX-License-Identifier: MIT
#include "profiles.h"
#include "input.h"
#include "mode.h"
#include "rumble.h"
#include "bt.h"
#include <algorithm>
#include <cstring>

namespace profiles {
namespace {
Bank ram, saved;
Input input;
uint8_t slot, page;
uint32_t revision;
bool stored;
enum Result : uint8_t { Ok, Invalid, Conflict, FlashError, Unavailable };
Result result;
enum Operation : uint8_t { Read, Edit, Activate, SaveSlot, Options, SaveOptions, Revert };
struct Metrics {
    uint64_t previous;
    uint16_t last, peak, gaps, frames;
    uint8_t axes[6];
    uint8_t output[6];
} metrics;

void put16(uint8_t *b, uint16_t value) {
    b[0] = uint8_t(value);
    b[1] = uint8_t(value >> 8);
}
void changed() {
    ++revision;
}
bool blank(const uint8_t *begin, const uint8_t *end) {
    return std::all_of(begin,end,[](uint8_t b) { return b == 0; });
}
} // namespace

bool valid(const Profile &p) {
    for (const auto &v : p.vibration) {
        if (v.source > Source::Stronger || v.gain > 100 || !v.hz || v.hz > 80 ||
            v.press > 100 || v.direct > 100) return false;
    }
    for (const auto &s : p.stick) {
        if (s.x < 96 || s.x > 160 || s.y < 96 || s.y > 160 ||
            s.inner > 45 || s.outer > 30 || s.curve > 2) return false;
    }
    const auto &m = p.motion;
    if (m.gate > 3 || m.x > 200 || m.y > 200 || m.noise > 100 ||
        m.filter > 95 || m.mix > 100 || m.invert > 3) return false;
    for (const auto &e : p.effect) {
        if (e.kind > Kind::Hair || e.start < 2 || e.start > 7 || e.end <= e.start ||
            e.end > 8 || !e.force || e.force > 8 || e.opposite > 100) return false;
    }
    return true;
}

Bank defaults() {
    Bank b{};
    constexpr uint8_t colors[][3] = {{0,192,36},{0,96,230},{255,126,0},{170,42,220}};
    for (unsigned i=0; i<count; ++i) std::memcpy(b.slots[i].rgb,colors[i],3);
    return b;
}
const Profile &DS5_FAST(current) current() { return ram.slots[slot]; }
uint8_t active() { return slot; }
uint8_t options() { return stage >= 3 ? ram.flags : 0; }

void init(uint32_t seed) {
    stored = load(saved);
    if (!stored) saved = defaults();
    ram = saved;
    slot = page = ram.boot;
    revision = seed;
    result = Ok;
    metrics = {};
    reset_input();
}

bool select(uint8_t next) {
    if (next >= count || next == slot) return false;
    if (m2::xbox) gip::rumble::cancel();
    slot = next;
    if constexpr (stage>=3) input.configure(current());
    if (m2::xbox && (options() & colors)) m2::refresh_light();
    changed();
    return true;
}

void command(const uint8_t *b, uint16_t n) {
    result = Invalid;
    if (n != 63 || b[0] != 'P' || b[1] != '4' || b[2] != 1 || b[3] > Revert) return;
    if (!m2::native() || !bt_is_connected() || !tud_ready()) {
        result = Unavailable;
        return;
    }
    const auto op = Operation(b[3]);
    const uint8_t index = b[4];
    if (op == Read) {
        if ((index > diagnostic && (index < 8 || index >= 8+count)) || !blank(b+5,b+n)) return;
        page = index;
        result = Ok;
        return;
    }
    if (index >= count) return;
    uint32_t expected;
    std::memcpy(&expected,b+5,4);
    if (revision != expected) { result = Conflict; return; }
    if (op == SaveSlot || op == SaveOptions) {
        if (std::memcmp(b+9,"SAVE",4)) return;
    } else if (!blank(b+9,b+13)) return;
    if (op != Edit && !blank(b+13+(op == Options), b+n)) return;
    switch (op) {
    case Edit: {
        Profile p;
        std::memcpy(&p,b+13,sizeof(p));
        if (!valid(p)) return;
        if constexpr (stage == 2) {
            // Inert RGB metadata can travel with a copied R4 slot. Never let
            // this stage silently edit M3/M4 mappings or trigger programs.
            if (std::memcmp(b+23,reinterpret_cast<const uint8_t *>(&ram.slots[index])+10,37)) return;
        }
        if constexpr (stage == 3) {
            if (std::memcmp(p.effect,ram.slots[index].effect,sizeof(p.effect))) return;
        }
        ram.slots[index] = p;
        changed();
        break;
    }
    case Activate:
        select(index);
        break;
    case Options:
        if (b[13] > (stage >= 3 ? 3 : 0)) return;
        ram.flags = b[13];
        ram.boot = index;
        changed();
        break;
    case SaveSlot:
    case SaveOptions: {
        // Never persist an unrelated temporary draft or a game-selected slot.
        Bank next = saved;
        if (op == SaveSlot) next.slots[index] = ram.slots[index];
        else {
            if (index != ram.boot) return;
            next.boot = index;
            next.flags = ram.flags;
        }
        if (!stored || next != saved) {
            if (!persist(next)) { result = FlashError; return; }
            saved = next;
            stored = true;
            changed();
        }
        break;
    }
    case Revert:
        ram.slots[index] = saved.slots[index];
        changed();
        break;
    default: return;
    }
    page = index;
    if (op==Options || ((op==Edit || op==Revert) && index==slot)) reset_input();
    result = Ok;
}

void DS5_FAST(frame) frame(uint64_t now, const uint8_t *body) {
    if (metrics.previous) {
        uint64_t dt = now - metrics.previous;
        metrics.last = uint16_t(std::min<uint64_t>(dt,65535));
        metrics.peak = std::max(metrics.peak,metrics.last);
        if (dt >= 8000 && metrics.gaps != UINT16_MAX) ++metrics.gaps;
    }
    ++metrics.frames;
    metrics.previous = now;
    std::memcpy(metrics.axes,body,6);
}
void disconnect() {
    metrics = {};
    reset_input();
    ++revision;
}

void reset_input() {
    if constexpr (stage>=3) {
        input={};
        input.configure(current());
    }
}
void DS5_FAST(process) process(uint8_t *body, uint64_t now, bool xbox) {
    if (options() & shortcuts) {
        if (!tud_ready()) input.chord={};
        else {
            auto choice=input.chord.sample(body,now,xbox && current().motion.gate);
            if (choice<count) select(choice);
            else if (choice==count) input.paused=!input.paused;
        }
    }
    input.apply(body,current(),now,xbox);
    std::memcpy(metrics.output,body,6);
}
void DS5_FAST(map_keys) map_keys(gip::Report &out, const uint8_t *body) {
    if (input.mapped) remap(out,body,current());
}

std::array<uint8_t,20> diagnostics() {
    std::array<uint8_t,20> d{stage,slot,ram.boot,options()};
    d[3] |= uint8_t((input.paused<<2) | (input.motion.engaged<<3) | (input.motion.calibrated<<4));
    put16(&d[4],metrics.last);
    put16(&d[6],metrics.peak);
    put16(&d[8],metrics.gaps);
    put16(&d[10],metrics.frames);
    std::memcpy(&d[12],&revision,4);
    gip::rumble::feedback(&d[16]);
    int8_t db=0;
    d[19]=bt_signal_sample(&db);
    d[18]=uint8_t(db);
    return d;
}

uint16_t report(uint8_t *b, uint16_t n) {
    if (n < 63) return 2;
    b[2] = 'P'; b[3] = '4'; b[4] = stage; b[5] = page; b[6] = result;
    std::memcpy(b+7,&revision,4);
    b[11] = uint8_t(slot | ram.boot << 2 | saved.boot << 4);
    b[12] = uint8_t(options() | saved.flags << 2 | stored << 4);
    if (page == diagnostic) {
        const auto stats = diagnostics();
        std::memset(b+13,0,50);
        std::memcpy(b+13,stats.data(),stats.size());
        std::memcpy(b+33,metrics.axes,6);
        std::memcpy(b+39,stage>=3 ? metrics.output : metrics.axes,6);
        put16(b+45,uint16_t(input.motion.bias[0]));
        put16(b+47,uint16_t(input.motion.bias[1]));
    } else {
        const Profile &p = page < count ? ram.slots[page] : saved.slots[page-8];
        std::memcpy(b+13,&p,sizeof(p));
    }
    return 63;
}
} // namespace profiles
