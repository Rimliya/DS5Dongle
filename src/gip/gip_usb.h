// SPDX-License-Identifier: MIT
#pragma once
#include "protocol.h"

namespace gip {
#ifdef DS5_GIP_M2
void begin_visit();
std::array<uint8_t, 20> last_trace();
#endif
void init_identity(uint32_t random_id, const char *board_hex);
void submit(const Report &report, bool connected = true);
void service();
// One-shot timer supplied by the main loop. no_timer cancels it.
void schedule(uint32_t now, uint32_t delay);
} // namespace gip
