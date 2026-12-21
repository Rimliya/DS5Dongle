// SPDX-License-Identifier: MIT
// Wire format: Microsoft [MS-GIPUSB] v1.0, sections 2.2 and 3.1.
// See docs/GIP-M0-M1.md for sources, attribution and the PC-only scope.
#include "protocol.h"
#ifdef DS5_GIP_M2
#include "rumble.h"
#endif
#include <algorithm>
#include <cstring>

namespace gip {
namespace {
constexpr uint8_t control = 1, hello = 2, status = 3, metadata = 4, power = 5;
constexpr uint8_t motor = 9, input = 0x20;
constexpr uint8_t system = 0x20, acme = 0x10, fragment = 0x80, initial = 0x40;
// The host caches the profile by VID/PID and the Hello major/minor pair.
constexpr uint8_t fw_major = 1, fw_minor = 1;
constexpr uint8_t mtu = 58;

// MS-GIPUSB 2.2.2, adapted for one gamepad. No secondary devices, security
// exchange, Guide, LED or audio. M1 accepts the standard motor message as
// a sink. The integrated M2 output runs only after START.
constexpr uint8_t description[] = {
    16,0, 1,0, 0,0, 0,0, 0,0, 0,0, 0,0, 194,0,
    // Device size and relative offsets of FW, HW, IN, OUT, type, interfaces.
    131,0, 22,0, 27,0, 28,0, 33,0, 37,0, 66,0, 0,0, 0,0, 0,0, 0,0,
    1, fw_major,0, fw_minor,0, 0,
    4, control, hello, status, metadata,
    3, control, metadata, power,
    1, 26,0, 'W','i','n','d','o','w','s','.','X','b','o','x','.',
             'I','n','p','u','t','.','G','a','m','e','p','a','d',
    // IController, IGamepad, INavigationController in GUID wire order.
    4,
    0x56,0xff,0x76,0x97,0xfd,0x9b,0x81,0x45,0xad,0x45,0xb6,0x45,0xbb,0xa5,0x26,0xd6,
    0x2c,0x40,0x2e,0x08,0xdf,0x07,0xe1,0x45,0xa5,0xab,0xa3,0x12,0x7a,0xf1,0x97,0xb5,
    0xe7,0x1f,0xf3,0xb8,0x86,0x73,0xe9,0x40,0xa9,0xf8,0x2f,0x21,0x26,0x3a,0xcf,0xb7,
    // MS-GIPUSB 5.1: Windows PC USB interface declaration. The host decides
    // how to handle this profile. No security packets are generated or relayed.
    // 7a34ce77-7de2-45c6-8ca4-0042c08bd94a
    0x77,0xce,0x34,0x7a,0xe2,0x7d,0xc6,0x45,0x8c,0xa4,0x00,0x42,0xc0,0x8b,0xd9,0x4a,
    2,
    23,0, input,14,0, 1,0, 0x10, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0,
    23,0, motor, 9,0, 1,0, 0x08, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0,
};
static_assert(sizeof(description) == description[14]);
static_assert(16 + description[16] + 1 + 2 * 23 == sizeof(description));

uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
void put16(uint8_t *p, uint16_t n) { p[0] = uint8_t(n); p[1] = uint8_t(n >> 8); }
uint8_t advance(uint8_t seq) { return seq == 255 ? 1 : uint8_t(seq + 1); }

// Treat both center codes as neutral. X increases right, GIP Y increases up.
int axis(int v) {
    return v < 128 ? (v - 127) * 32768 / 127 : (v - 128) * 32767 / 127;
}
} // namespace

#ifdef DS5_GIP_M2
void DS5_FAST(encode_state) encode_state(const uint8_t *p, Report &out) {
#else
bool decode_ds5(const uint8_t *frame, size_t size, Report &out) {
    if (!frame || size < 3 + 63 || frame[0] != 0xa1 || frame[1] != 0x31 ||
        (frame[2] & 3) != 1) return false;
    const uint8_t *p = frame + 3;
#endif
    // USBGetStateData body, see src/utils.h. No dependence on bitfield ABI.
    constexpr uint8_t dpad[] = {1, 9, 8, 10, 2, 6, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t face = p[7], buttons = p[8];
    out[0] = uint8_t(((face & 0x60) >> 1) | ((face & 0x10) << 2) | (face & 0x80) |
                     ((buttons & 0x10) >> 1) | ((buttons & 0x20) >> 3));
    out[1] = uint8_t(dpad[face & 15] | ((buttons & 3) << 4) | (buttons & 0xc0));
    for (int i = 0; i < 2; ++i) {
        const uint8_t value = p[4 + i];
        put16(&out[2 + 2*i], uint16_t((value << 2) | (value >> 6)));
        put16(&out[6 + 4*i], uint16_t(axis(p[2*i])));
        put16(&out[8 + 4*i], uint16_t(axis(255 - p[2*i + 1])));
    }
#ifndef DS5_GIP_M2
    return true;
#endif
}

void Session::transition(State state, uint32_t deadline) {
    state_ = state;
    deadline_ = deadline;
    pending_ = 0; // ignore a superseded IN completion, never reuse its buffer
}

void Session::open(uint32_t random_id, uint32_t now) {
    *this = {};
    random_id_ = random_id;
    transition(State::Arrival, now);
}

void Session::resume() {
    input_required_ = true;
}

void Session::receive(const uint8_t *data, size_t size, uint32_t now) {
    if (!data || size > 64) return;
    // Only small, unfragmented downstream messages are in this profile. A
    // USB transaction may contain more than one of them (MS-GIPUSB 3.1.5.3).
    while (size >= 4) {
        const size_t n = 4u + data[3];
        if (n > size || (data[1] & (initial | fragment))) return;
        std::memcpy(trace_.header.data(), data, trace_.header.size());
        // The older Microsoft GIP metadata-request trace includes sequence
        // zero. Accept that request only. Never generate a zero sequence.
        if ((data[1] & 15) == 0 && (data[2] || data[0] == metadata)) command(data, now);
        data += n;
        size -= n;
    }
}

void Session::command(const uint8_t *p, uint32_t now) {
    const uint8_t type = p[0], flags = p[1], seq = p[2], length = p[3];
    if (state_ == State::PowerDown || state_ == State::ResetDelay) return;
    if (type == control && flags == system && length == 9) {
        // Only the ACK for this metadata transfer can move its byte cursor.
        if ((state_ != State::WaitAck && state_ != State::Metadata) ||
            seq != metadata_seq_ || p[4] != 0 || p[5] != metadata || p[6] != system) return;
        // Offset is a 32-bit LE field. This profile never sends 64 KiB.
        if (le16(p + 9)) return;
        const uint16_t received = le16(p + 7);
        const uint16_t sent = pending_ == metadata ? fragment_end_ : offset_;
        if (received > sent) return;
        // A delayed duplicate must not abort the completion marker.
        if (state_ == State::Metadata && offset_ == sizeof(description)) return;
        // Remaining Buffer is a capacity, not necessarily the exact remainder.
        const uint16_t room = le16(p + 11);
        if (!room && received < sizeof(description)) return;
        window_end_ = uint16_t(std::min<size_t>(sizeof(description), received + room));
        ++trace_.acks;
        trace_.accepted = uint8_t(received);
        offset_ = received;
        transition(State::Metadata, now);
        return;
    }

    if (type == metadata && (flags & system) && length == 0) {
#ifdef DS5_GIP_M2
        if (active()) rumble::cancel();
#endif
        ++trace_.requests;
        metadata_seq_ = seq ? seq : 1;
        offset_ = 0;
        window_end_ = sizeof(description);
        start_after_metadata_ = false;
        transition(State::Metadata, now);
    } else if (type == power && (flags & system) && (length == 1 || length == 15)) {
#ifdef DS5_GIP_M2
        if (p[4] == 1 || p[4] == 4 || p[4] == 5 || p[4] == 7) rumble::cancel();
#endif
        switch (p[4]) {
            case 0: // START also works directly after Hello (cached metadata).
                if (state_ == State::WaitAck ||
                    (state_ == State::Metadata && offset_ != sizeof(description))) return;
                ++trace_.starts;
                input_required_ = true;
                fast_status_ = 10;
                // A host may pack START after the final ACK in the same OUT.
                // Always finish the zero-length confirmation before status.
                if (state_ == State::Metadata) start_after_metadata_ = true;
                else transition(State::Active, now);
                break;
            case 1: // STOP
                if (state_ != State::Off) transition(State::Idle);
                break;
            case 5: // Quiesce on focus change, retain input
                break;
            case 4: case 7: // OFF / RESET
                resetting_ = p[4] == 7;
                ack_ = {};
                transition(State::PowerDown);
                return;
            default: return;
        }
    } else if (type != motor || (flags & system) || length != 9) {
        return; // no security commands or authentication responses
#ifdef DS5_GIP_M2
    } else if (active()) {
        rumble::command(p + 4, now);
#endif
    }
    if (flags & acme) ack_ = {type, uint8_t(flags & system), seq, length};
}

uint32_t Session::prepare(uint32_t now, const Report &latest, Packet &tx, uint8_t &size) {
    size = 0;
    const int32_t remaining = int32_t(deadline_ - now);
    if (state_ == State::WaitAck && remaining <= 0) {
        ++trace_.timeouts;
        transition(State::Arrival, now);
    }
    if (state_ == State::ResetDelay && remaining <= 0) open(random_id_, now);
    if (ack_[0]) {
        tx = {control, system, ack_[2], 9, 0, ack_[0], ack_[1], ack_[3]};
        size = 13;
    } else if (state_ == State::Arrival && remaining <= 0) {
        // The high 32 bits of the primary device ID are 0000FFFB (2.2.1.3).
        tx = {hello, system, system_seq_, 28, 0,0,0,0, 0xfb,0xff,0,0,
              0,0,0,0, fw_major,0, fw_minor,0, 0,0, 0,0, 1,0, 1,0, 1,0, 1,0};
        put16(&tx[4], uint16_t(random_id_));
        put16(&tx[6], uint16_t(random_id_ >> 16));
        put16(&tx[12], vid);
        put16(&tx[14], pid);
        size = 32;
    } else if (state_ == State::Metadata) {
        const uint8_t count = uint8_t(std::min<size_t>(mtu, window_end_ - offset_));
        fragment_end_ = offset_ + count;
        const uint16_t tlo = offset_ ? offset_ : sizeof(description);
        tx[0] = metadata;
        tx[1] = system | fragment;
        if (!offset_) tx[1] |= initial;
        // Request periodic ACKs too if a slow bus stretches this short transfer.
        if (count && (!offset_ || fragment_end_ == window_end_ || now - deadline_ >= 60)) tx[1] |= acme;
        tx[2] = metadata_seq_;
        // Pad the length or TLO varint to keep a six-byte header, including
        // the zero-length transfer-complete message after the final ACK.
        tx[3] = uint8_t(count | (tlo < 128 ? 0x80 : 0));
        tx[4] = tlo < 128 ? 0 : uint8_t(tlo | 0x80);
        tx[5] = tlo < 128 ? uint8_t(tlo) : uint8_t(tlo >> 7);
        std::memcpy(&tx[6], description + offset_, count);
        size = 6 + count;
    } else if (state_ == State::PowerDown || (state_ == State::Active && remaining <= 0)) {
        tx = {status, system, system_seq_, 4, uint8_t(state_ == State::Active ? 0x80 : 0)};
        size = 8;
    } else if (state_ == State::Active && (input_required_ || latest != last_)) {
        tx[0] = input;
        tx[1] = 0;
        tx[2] = input_seq_;
        tx[3] = uint8_t(latest.size());
        std::memcpy(&tx[4], latest.data(), latest.size());
        size = 4 + tx[3];
    } else if (state_ == State::Off || state_ == State::Idle) {
        return no_timer;
    } else {
        return uint32_t(remaining);
    }
    pending_ = tx[0];
    return 0;
}

void Session::complete(uint32_t now, const Packet &tx, bool success) {
    const uint8_t sent = pending_;
    pending_ = 0;
    if (!success) return;
    switch (sent) {
        case control:
            if (ack_[2] == tx[2] && ack_[0] == tx[5]) ack_ = {};
            break;
        case hello:
            ++trace_.hellos;
            system_seq_ = advance(system_seq_);
            deadline_ = now + 500;
            break;
        case metadata:
            offset_ = fragment_end_;
            if (tx[1] & acme) transition(State::WaitAck, now + 1000);
            else if (tx[3] == 0) {
                ++trace_.completions;
                transition(start_after_metadata_ ? State::Active : State::Idle, now);
            }
            break;
        case status:
            system_seq_ = advance(system_seq_);
            if (state_ == State::PowerDown) {
                transition(resetting_ ? State::ResetDelay : State::Off, now + 500);
            } else {
                deadline_ = now + (fast_status_ ? 1000 : 20000);
                if (fast_status_) --fast_status_;
            }
            break;
        case input:
            ++trace_.inputs;
            input_seq_ = advance(input_seq_);
            std::memcpy(last_.data(), &tx[4], last_.size());
            input_required_ = false;
            break;
    }
}

std::array<uint8_t, 16> Session::diagnostics() const {
    // Only read on request. Keep the OUT header, never the payload.
    return {uint8_t(state_), pending_, trace_.hellos, trace_.requests, trace_.acks,
            trace_.accepted, trace_.completions, trace_.starts, trace_.timeouts,
            uint8_t(trace_.inputs), uint8_t(trace_.inputs >> 8), uint8_t(offset_),
            trace_.header[0], trace_.header[1], trace_.header[2], trace_.header[3]};
}
} // namespace gip
