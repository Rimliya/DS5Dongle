// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace m2 {
// Classic HCI Read RSSI is a signed offset in dB. Zero is an in-range
// measurement, not a sentinel. Keep the valid flag separate for all 256 codes.
struct RadioSample {
    int8_t value{};
    bool valid{}, pending{}, requested{};
    uint64_t started{}, received{};

    void complete(int8_t db, uint64_t now) {
        if (!pending) return;
        value = db;
        valid = true;
        pending = false;
        received = now;
    }
    void fail() { valid = pending = false; value = 0; }

    template<class Request>
    bool read(uint64_t now, int8_t *out, Request request) {
        if (pending && now - started >= 1'000'000) fail();
        // Timer-free. Only a diagnostic read can ask the radio for a sample.
        if (!pending && (!requested || now - started >= 100'000)) {
            started = now;
            pending = requested = true;
            if (!request()) fail();
        }
        if (valid && now - received >= 3'000'000) valid = false;
        if (out) *out = valid ? value : 0;
        return valid;
    }
};
} // namespace m2
