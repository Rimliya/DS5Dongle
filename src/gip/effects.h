// SPDX-License-Identifier: MIT
#pragma once
#include "profiles.h"
#include <algorithm>

namespace profiles {
// Both sides use the unmodified trigger position. A squeeze of the opposite
// trigger can gate a custom effect. The raw value is also used by GIP rumble.
inline bool enabled(const Effect &e, uint8_t other, bool held=false) {
    if (e.kind==Kind::Off) return false;
    if (!e.opposite) return true;
    const int threshold=(e.opposite*255+99)/100;
    return other>=(held ? std::max(1,threshold-4) : threshold);
}

struct Actuator {
    bool gate{}, wait_release{}, loud{}, kicking{}, cooling{};
    uint32_t began{};
    static constexpr uint32_t pulse_ms=60, cooldown_ms=140;
    bool sample(const Effect &e, uint8_t pos, uint8_t other) {
        if (pos<5) wait_release=false;
        // Engage just off neutral, with hysteresis. Return the mechanism to
        // Off at rest even when a profile is active indefinitely.
        bool active=!wait_release && enabled(e,other,gate) && pos>=(gate ? 5 : 10);
        if (active==gate) return false;
        gate=active;
        if (!active) kicking=false;
        return true;
    }
    void stop() {
        wait_release=wait_release || gate;
        // A cancel ends the pulse, but does not bypass the cooldown.
        gate=loud=kicking=false;
    }
    bool burst(uint8_t level, uint32_t now, uint32_t &next) {
        const uint32_t elapsed=now-began;
        if (cooling && elapsed>=cooldown_ms) cooling=false;
        if (kicking && (elapsed>=pulse_ms || level==0 || !gate)) kicking=false;
        const bool rise=level>=15 && !loud;
        if (level<=6) loud=false;
        else if (rise) loud=true;
        if (rise && gate && !cooling) {
            began=now;
            cooling=kicking=true;
        }
        if (kicking) next=std::min(next,pulse_ms-(now-began));
        return kicking;
    }
};

// 11-byte DS5 trigger program. Input is range-checked before it enters RAM.
// 0x25 has two zone bits and one strength. 0x21/26 have 3 bits per zone.
inline void program_effect(uint8_t (&out)[11], const Effect &e, uint8_t hz) {
    const uint16_t mask = e.kind==Kind::Weapon ? (1u<<e.start)|(1u<<e.end) :
        e.kind==Kind::Recoil ? 0x3ffu : (0x3ffu<<e.start)&0x3ffu;
    out[1]=uint8_t(mask);
    out[2]=uint8_t(mask>>8);
    if (e.kind==Kind::Weapon) {
        out[0]=0x25;
        out[3]=uint8_t(e.force-1);
        return;
    }
    out[0]=e.kind==Kind::Recoil ? 0x26 : 0x21;
    uint32_t zones=0;
    for (unsigned i=0; i<10; ++i)
        if (mask&(1u<<i)) zones|=uint32_t(e.force-1)<<(3*i);
    for (unsigned i=0; i<4; ++i) out[i+3]=uint8_t(zones>>(8*i));
    if (e.kind==Kind::Recoil) out[9]=hz;
}
} // namespace profiles
