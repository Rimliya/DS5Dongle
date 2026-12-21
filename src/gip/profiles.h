// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include "protocol.h"

#ifndef DS5_GIP_STAGE
#define DS5_GIP_STAGE 4
#endif

namespace profiles {
inline constexpr uint8_t stage = DS5_GIP_STAGE;
static_assert(stage >= 2 && stage <= 4);
inline constexpr unsigned count = 4;
inline constexpr uint8_t shortcuts = 1, colors = 2;
inline constexpr uint8_t diagnostic = 4;

enum class Source : uint8_t { Off, Auto, Heavy, Light, Stronger };
struct Vibration {
    Source source = Source::Off;
    uint8_t gain = 35, hz = 30, press = 20, direct = 100;
    bool operator==(const Vibration &) const = default;
};
struct Stick {
    uint8_t x = 128, y = 128, inner = 0, outer = 0, curve = 0;
    bool operator==(const Stick &) const = default;
};
struct Motion {
    uint8_t gate = 0, x = 50, y = 50, noise = 20, filter = 40, mix = 100, invert = 0;
    bool operator==(const Motion &) const = default;
};
enum class Kind : uint8_t { Off, Resistance, Weapon, Recoil, Hair };
struct Effect {
    Kind kind = Kind::Off;
    uint8_t start = 3, end = 6, force = 3, opposite = 0;
    bool operator==(const Effect &) const = default;
};

// One USB transfer per slot. Byte fields, no padding, native v5 stays independent.
// Each remap nibble = 0..13 destination, 14 disabled, 15 unchanged.
struct Profile {
    Vibration vibration[2]{};   // 0
    Stick stick[2]{};           // 10
    Motion motion{};            // 20
    Effect effect[2]{};         // 27
    uint8_t map[10] = {255,255,255,255,255,255,255,255,255,255}; // 37
    uint8_t rgb[3] = {0,192,36}; // 47
    bool operator==(const Profile &) const = default;
};
static_assert(sizeof(Profile) == 50 && offsetof(Profile, map) == 37 && offsetof(Profile, rgb) == 47);
struct Bank {
    Profile slots[count]{};
    uint8_t boot{}, flags{};
    bool operator==(const Bank &) const = default;
};
static_assert(sizeof(Bank) == 202);

bool valid(const Profile &p);
Bank defaults();
const Profile &current();
uint8_t active();
uint8_t options();
void init(uint32_t seed);
bool select(uint8_t slot);
// Native F6 SET and F9 GET extension. F9 bytes 0..1 belong to RSSI/audio.
void command(const uint8_t *bytes, uint16_t length);
uint16_t report(uint8_t *out, uint16_t length);
std::array<uint8_t,20> diagnostics();
void frame(uint64_t now, const uint8_t *body);
void process(uint8_t *body, uint64_t now, bool xbox);
void map_keys(gip::Report &out, const uint8_t *body);
void reset_input();
void disconnect();

// Platform storage. Inactive copy only, always verify against XIP.
bool load(Bank &data);
bool persist(const Bank &data);
} // namespace profiles
