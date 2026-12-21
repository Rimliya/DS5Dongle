// SPDX-License-Identifier: MIT
#include "profiles.h"
#include "utils.h"
#include "pico/btstack_flash_bank.h"
#include "pico/flash.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include <algorithm>
#include <cstring>

extern "C" uint8_t __flash_binary_end;

namespace profiles {
namespace {
// Two sectors immediately before config.cpp's original v5 page. Bluetooth
// keys and the SDK's last sector are untouched. Only the idle side is erased.
constexpr uint32_t start = PICO_FLASH_BANK_STORAGE_OFFSET - 3 * FLASH_SECTOR_SIZE;
static_assert(start % FLASH_SECTOR_SIZE == 0 && start < PICO_FLASH_SIZE_BYTES);
constexpr uint32_t magic = 0x31463450; // P4F1
struct Page {
    uint32_t marker;
    uint32_t sequence;
    Bank bank;
    uint8_t padding[FLASH_PAGE_SIZE - 12 - sizeof(Bank)];
    uint32_t checksum;

    uint32_t calculate() const {
        return crc32(reinterpret_cast<const uint8_t *>(this),offsetof(Page,checksum));
    }
    bool good() const {
        return marker == magic && checksum == calculate() && bank.boot < count &&
            bank.flags <= 3 && std::all_of(std::begin(bank.slots),std::end(bank.slots),valid);
    }
};
static_assert(sizeof(Page) == FLASH_PAGE_SIZE);

struct Job {
    uint32_t offset;
    Page image;
};
Job job;
int live = -1;
uint32_t generation;
bool available() {
    return reinterpret_cast<uintptr_t>(&__flash_binary_end) <= XIP_BASE + start;
}
uint32_t offset(int side) { return start + side * FLASH_SECTOR_SIZE; }
const uint8_t *address(int side) { return reinterpret_cast<const uint8_t *>(XIP_BASE + offset(side)); }
void program(void *param) {
    const auto &req = *static_cast<Job *>(param);
    const uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(req.offset,FLASH_SECTOR_SIZE);
    flash_range_program(req.offset,reinterpret_cast<const uint8_t *>(&req.image),FLASH_PAGE_SIZE);
    restore_interrupts(irq);
}
} // namespace

bool load(Bank &data) {
    live = -1;
    generation = 0;
    if (!available()) return false;
    for (int i=0; i<2; ++i) {
        std::memcpy(&job.image,address(i),sizeof(Page));
        if (!job.image.good() || (live >= 0 && int32_t(job.image.sequence-generation) <= 0)) continue;
        live = i;
        generation = job.image.sequence;
        data = job.image.bank;
    }
    return live >= 0;
}

bool persist(const Bank &data) {
    if (!available()) return false;
    const int next = live == 0 ? 1 : 0;
    job.offset = offset(next);
    auto &p = job.image;
    p.marker = magic;
    p.sequence = generation + 1;
    p.bank = data;
    std::fill(std::begin(p.padding),std::end(p.padding),0xff);
    p.checksum = p.calculate();
    if (!p.good() || flash_safe_execute(program,&job,1000) != PICO_OK ||
        std::memcmp(address(next),&p,sizeof(Page))) return false;
    live = next;
    generation = p.sequence;
    return true;
}
} // namespace profiles
