// SPDX-License-Identifier: MIT
#pragma once
#include "profiles.h"
#include "protocol.h"

namespace profiles {
// Per Bluetooth link, core 0. Operate on the host-facing copy only.
struct MotionState {
    int bias[2]{}, origin[2]{}, sum[2]{}, count{};
    uint64_t first{}, previous{};
    float filtered[2]{};
    bool calibrated{}, engaged{};
    void update(uint8_t *body, const Motion &m, uint64_t now, bool paused);
};
void stick(uint8_t *xy, const Stick &s);
void remap(gip::Report &report, const uint8_t *body, const Profile &profile);

struct Gesture {
    static constexpr uint8_t none = 255;
    uint64_t first{}, previous{};
    uint8_t candidate = none;
    bool latched{};
    uint8_t sample(uint8_t *body, uint64_t now, bool gyro_enabled);
};
struct Input {
    Gesture chord{};
    MotionState motion{};
    bool paused{};
    bool mapped{}, tuned[2]{}, hair[2]{};
    void configure(const Profile &p);
    void apply(uint8_t *body, const Profile &p, uint64_t now, bool xbox);
};
} // namespace profiles
