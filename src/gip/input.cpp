// SPDX-License-Identifier: MIT
#include "input.h"
#include "effects.h"
#include <algorithm>
#include <cmath>

namespace profiles {
namespace {
float unit(int value, int center) {
    return float(value-center) / float(value < center ? center : 255-center);
}
uint8_t rounded(float v) {
    return uint8_t(std::clamp(v+0.5f,0.0f,255.0f));
}
int read16(const uint8_t *bytes) {
    return int16_t(uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8));
}
} // namespace

void DS5_FAST(stick) stick(uint8_t *xy, const Stick &s) {
    if (s == Stick{}) return;
    const float x=unit(xy[0],s.x), y=unit(xy[1],s.y);
    const float r=std::sqrt(x*x+y*y);
    const float inner=float(s.inner)*0.01f;
    if (r <= inner) { xy[0]=xy[1]=128; return; }
    // A center-only trim preserves the calibrated square, including corners.
    float scale=1;
    if (s.inner || s.outer || s.curve) {
        float t=std::min(1.0f,(r-inner)/(1.0f-inner-float(s.outer)*0.01f));
        if (s.curve == 1) t *= t;
        else if (s.curve == 2) t *= 2.0f-t;
        scale=t/r;
    }
    xy[0]=rounded(128+x*scale*(x < 0 ? 128 : 127));
    xy[1]=rounded(128+y*scale*(y < 0 ? 128 : 127));
}

void DS5_FAST(motion) MotionState::update(uint8_t *body, const Motion &m, uint64_t now, bool paused) {
    // Signed gyro counts. DS5 report body offsets 17 (horizontal) and 15
    // (vertical). No integration: synthesize a turn rate, not a position.
    const int raw[2]={read16(body+17),read16(body+15)};
    const auto dt=now-previous;
    if (previous && dt > 150'000) *this={};
    previous=now;
    const bool touch=!(body[32]&128) || !(body[36]&128);
    const bool aiming=!paused && (m.gate==3 || (m.gate==1 && body[4]>=64) || (m.gate==2 && touch));

    // Learn only in a quiet window. No recentering while L2/touch is aiming.
    // Always-on allows one initial trim and subsequent trims only when paused.
    const bool quiet=(!aiming || (m.gate==3 && !calibrated)) &&
        std::abs(raw[0])<=80 && std::abs(raw[1])<=80 && std::abs(read16(body+19))<=80;
    if (!quiet || std::abs(raw[0]-origin[0])>24 || std::abs(raw[1]-origin[1])>24)
        count=0;
    if (quiet) {
        if (!count) {
            first=now;
            for (int i=0;i<2;++i) { origin[i]=raw[i]; sum[i]=0; }
        }
        ++count;
        for (int i=0;i<2;++i) sum[i]+=raw[i];
        if (now-first>=400'000 && count>=24) {
            for (int i=0;i<2;++i) bias[i]=sum[i]/count;
            count=0;
            calibrated=true;
        } else if (count>=2048) count=0;
    }
    if (!aiming) {
        engaged=false;
        filtered[0]=filtered[1]=0;
        return;
    }
    const float us=float(std::clamp<uint64_t>(dt,250,20000));
    const float alpha=engaged ? us/(us+float(m.filter)*200.0f) : 1.0f;
    for (int i=0;i<2;++i) {
        int v=raw[i]-bias[i];
        const int dead=int(m.noise);
        v=v>dead ? v-dead : v < -dead ? v+dead : 0;
        if (!(m.invert & (1<<i))) v=-v;
        filtered[i]+=alpha*(float(v)-filtered[i]);
        const float sensitivity=float(i==0 ? m.x : m.y);
        // 100 sensitivity + 100% mix gives ~full deflection at 2048 counts.
        const float delta=filtered[i]*sensitivity*float(m.mix)/160000.0f;
        body[2+i]=rounded(float(body[2+i])+delta);
    }
    engaged=true;
}

void DS5_FAST(remap) remap(gip::Report &r, const uint8_t *body, const Profile &p) {
    // The 14 usable GIP bits followed by pad click, mute, Fn L/R, paddles L/R.
    // Snapshot all sources before OR'ing destinations. No cascade on swaps.
    uint32_t keys=(uint32_t(r[0]) | (uint32_t(r[1])<<8)) >> 2;
    keys |= (uint32_t(body[9] & 6)<<13) | (uint32_t(body[9] & 0xf0)<<12);
    uint16_t out=0;
    for (unsigned i=0; keys; ++i, keys>>=1) {
        if (!(keys&1)) continue;
        unsigned dest=(p.map[i/2] >> (4*(i%2))) & 15;
        if (dest==15) dest=i;
        if (dest<14) out |= uint16_t(4u<<dest);
    }
    if ((out&0x300)==0x300) out &= ~0x300;
    if ((out&0xc00)==0xc00) out &= ~0xc00;
    r[0]=uint8_t(out);
    r[1]=uint8_t(out>>8);
}

uint8_t DS5_FAST(gesture) Gesture::sample(uint8_t *body, uint64_t now, bool gyro_enabled) {
    // L3 + R3 + one cardinal (slots, clockwise), or triangle (gyro pause).
    // Once recognized consume the combination until both stick clicks lift.
    const uint8_t sticks=body[8]&0xc0, pad=body[7]&15;
    const bool triangle=body[7]&128;
    const bool direction=pad<=6 && !(pad&1);
    uint8_t choice=none;
    if (sticks==0xc0 && !(body[8]&0x30) && !(body[7]&0x70)) {
        if (direction && !triangle) choice=pad/2;
        if (gyro_enabled && pad==8 && triangle) choice=count;
    }
    if (!sticks) latched=false;
    if (choice==none && !latched) { candidate=none; return none; }
    body[8] &= 0x3f;
    if (direction) body[7]=uint8_t((body[7]&0xf0)|8);
    if (triangle) body[7] &= 0x7f;
    if (latched) return none;
    if (choice!=candidate || now-previous>150'000) first=now;
    candidate=choice;
    previous=now;
    if (now-first<700'000) return none;
    latched=true;
    candidate=none;
    return choice;
}

void Input::configure(const Profile &p) {
    motion={};
    paused=false;
    hair[0]=hair[1]=false;
    mapped=std::any_of(std::begin(p.map),std::end(p.map),[](uint8_t b){return b!=255;});
    for (int i=0;i<2;++i) tuned[i]=(p.stick[i]!=Stick{});
}
void DS5_FAST(adjust) Input::apply(uint8_t *body, const Profile &p, uint64_t now, bool xbox) {
    for (int i=0;i<2;++i) if (tuned[i]) stick(body+i*2,p.stick[i]);
    if (xbox && p.motion.gate) motion.update(body,p.motion,now,paused);
    if constexpr (stage>=4) {
        if (!xbox) return;
        const uint8_t raw[]={body[4],body[5]};
        for (unsigned i=0;i<2;++i) {
            const auto &e=p.effect[i];
            hair[i]=e.kind==Kind::Hair && enabled(e,raw[1-i],hair[i]);
            if (hair[i]) {
                // Full output at the resistance start, preserving intermediate travel.
                body[4+i]=uint8_t(std::min(255, (raw[i]*10+e.start/2)/e.start));
            }
        }
    }
}
} // namespace profiles
