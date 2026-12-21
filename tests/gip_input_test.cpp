// SPDX-License-Identifier: MIT
#include "gip/input.h"
#include "gip/effects.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

static void sticks() {
    using namespace profiles;
    for (unsigned x=0;x<256;++x) for (unsigned y=0;y<256;++y) {
        uint8_t v[2]={uint8_t(x),uint8_t(y)};
        stick(v,{});
        assert(v[0]==x && v[1]==y);
    }
    for (uint8_t center : {96,127,128,129,160}) {
        for (uint8_t curve : {0,1,2}) {
            for (uint8_t inner : {0,1,15,45}) for (uint8_t outer : {0,5,30}) {
                Stick s{center,center,inner,outer,curve};
                uint8_t prev=0;
                for (int x=0;x<256;++x) {
                    uint8_t v[2]={uint8_t(x),center};
                    stick(v,s);
                    assert(v[0]>=prev && v[1]==128);
                    if (!x || x==255) assert(v[0]==x);
                    if (x==center) assert(v[0]==128);
                    prev=v[0];
                }
            }
        }
    }
    uint8_t v[2]={140,140};
    stick(v,{128,128,15,0,0});
    assert(v[0]==128 && v[1]==128);
    v[0]=v[1]=255;
    stick(v,{128,128,10,10,1});
    assert(v[0]==218 && v[1]==218);
    std::puts("PASS 65,536 neutral transform pairs, 180 monotonic curves, full scale, trim and circular deadzone");
}

static void motion() {
    using namespace profiles;
    uint8_t d[63]{};
    d[32]=d[36]=128;
    MotionState gyro;
    Motion m{1,100,100,5,0,100,0};
    auto tick=[&](int x,int y,int t,bool paused=false) {
        d[2]=d[3]=128;
        d[17]=uint8_t(x); d[18]=uint8_t(x>>8);
        d[15]=uint8_t(y); d[16]=uint8_t(y>>8);
        gyro.update(d,m,t,paused);
    };
    for(int t=1;t<=450001;t+=1000) tick(38,-30,t);
    assert(!gyro.engaged && gyro.calibrated && gyro.bias[0]==38 && gyro.bias[1]==-30);
    d[4]=64;
    tick(40,-32,451001);
    assert(gyro.engaged && d[2]==128 && d[3]==128);
    tick(1067,-1059,452001);
    assert(d[2]==64 && d[3]==192);
    m.invert=3;
    tick(1067,-1059,453001);
    assert(d[2]==192 && d[3]==64);
    tick(32767,-32768,454001);
    assert(d[2]==255 && d[3]==0);
    m.mix=50;
    tick(1067,-1059,455001);
    assert(d[2]==160 && d[3]==96);
    m.filter=90;
    tick(-500,-500,456001);
    assert(d[2]>128);
    tick(1067,-1059,457001,true);
    assert(!gyro.engaged && d[2]==128 && d[3]==128);
    m.gate=2;
    tick(1067,-1059,458001);
    assert(!gyro.engaged);
    d[36]=0;
    tick(1067,-1059,459001);
    assert(gyro.engaged && d[2]==160);
    d[36]=128;
    tick(1067,-1059,460001);
    assert(!gyro.engaged && !gyro.filtered[0]);
    m.gate=3;
    tick(1067,-1059,660001);
    assert(gyro.engaged && !gyro.calibrated && !gyro.bias[0]);
    Profile p;
    p.motion=m;
    Input in;
    in.configure(p);
    d[2]=123;
    in.apply(d,p,661001,false);
    assert(d[2]==123);
    in.apply(d,p,662001,true);
    assert(d[2]>123);
    std::puts("PASS gyro trim, drift, signed endpoints, two axes, gates, filter, mix, pause, resume and native bypass");
}

static void maps() {
    using namespace profiles;
    uint8_t body[63]{};
    for (unsigned src=0;src<20;++src) for (unsigned dst=0;dst<16;++dst) {
        Profile p;
        const auto shift=(src%2)*4;
        p.map[src/2]=uint8_t((255^(15<<shift))|(dst<<shift));
        auto bit=(4u<<src);
        gip::Report r{uint8_t(bit),uint8_t(bit>>8),7,8,9};
        body[9]=src<14 ? 0 : uint8_t(1u<<(src<16 ? src-13 : src-12));
        remap(r,body,p);
        auto target=dst==15 ? src : dst;
        assert((r[0]+256u*r[1])==(target<14 ? 4u<<target : 0u));
        assert(r[2]==7 && r[3]==8 && r[4]==9);
    }
    Profile p;
    p.map[1]=0x23;
    gip::Report r{0x10,0x0f};
    body[9]=0;
    remap(r,body,p);
    assert(r[0]==0x20 && !r[1]);
    std::puts("PASS 320 Xbox source/target pairs, Edge buttons, swaps and D-pad conflict neutralization");
}

static void triggers() {
    using namespace profiles;
    unsigned checked=0;
    for (auto kind : {Kind::Resistance,Kind::Weapon,Kind::Recoil,Kind::Hair})
        for (uint8_t start=2;start<=7;++start)
            for (uint8_t end=start+1;end<=8;++end)
                for (uint8_t force=1;force<=8;++force) {
                    uint8_t bytes[11]{};
                    program_effect(bytes,{kind,start,end,force,0},80);
                    const int mask=bytes[1]+256*bytes[2];
                    assert(mask>0 && mask<1024 && !bytes[7] && !bytes[8] && !bytes[10]);
                    if (kind==Kind::Weapon) {
                        assert(bytes[0]==0x25 && mask==((1<<start)+(1<<end)));
                        assert(bytes[3]==force-1 && !bytes[4] && !bytes[5] && !bytes[6] && !bytes[9]);
                    } else {
                        const bool pulse=kind==Kind::Recoil;
                        assert(bytes[0]==(pulse ? 0x26 : 0x21) && bytes[9]==(pulse ? 80 : 0));
                        const uint32_t zones=bytes[3]+(bytes[4]<<8)+(bytes[5]<<16)+(uint32_t(bytes[6])<<24);
                        assert(zones < (1u<<30));
                        for (int i=0;i<10;++i) {
                            bool active=pulse || i>=start;
                            assert(((mask>>i)&1)==active);
                            assert(int((zones>>(3*i))&7)==(active ? force-1 : 0));
                        }
                    }
                    ++checked;
                }
    assert(checked==672);
    Actuator a;
    const Effect kick{Kind::Recoil,3,6,3,20};
    assert(!a.sample(kick,10,50) && a.sample(kick,10,51));
    const uint32_t origin=UINT32_MAX-30;
    uint32_t next=UINT32_MAX;
    assert(!a.burst(14,origin,next));
    assert(a.burst(15,origin,next) && next==60);
    assert(a.burst(90,origin+59,next) && next==1);
    assert(!a.burst(90,origin+60,next));
    a.stop();
    assert(!a.sample(kick,100,100));
    assert(!a.sample(kick,0,0) && a.sample(kick,100,100));
    assert(!a.burst(15,origin+139,next));
    assert(!a.burst(6,origin+140,next));
    next=UINT32_MAX;
    assert(a.burst(15,origin+141,next) && next==60);
    Profile p;
    p.effect[0]=p.effect[1]={Kind::Hair,3,6,2,25};
    Input in;
    in.configure(p);
    uint8_t body[63]={128,128,128,128,30,90};
    in.apply(body,p,1,true);
    assert(body[4]==100 && body[5]==90); // RT gate uses the original LT
    body[4]=77;
    in.apply(body,p,2,true);
    assert(body[4]==255 && body[5]==255);
    std::puts("PASS 672 trigger program combinations, pulse rollover, cooldown after cancel, raw hair gates");
}

int main() { sticks(); motion(); maps(); triggers(); }
