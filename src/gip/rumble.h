// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>

struct SetStateData;

namespace gip::rumble {
void controller(uint16_t firmware, bool edge);
void reset_counters();
void command(const uint8_t *payload, uint32_t now);
void cancel();
void end_visit();
void send_failed();
void position(uint8_t left, uint8_t right, uint32_t now);
void feedback(uint8_t *two_bytes);
void disconnected();
void overlay(SetStateData &state);
std::array<uint8_t, 20> diagnostics();
} // namespace gip::rumble
