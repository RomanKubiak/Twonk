#include "Flash.hpp"

#include <cstring>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "pico_hw.h"

namespace prophet::flash {

namespace {

constexpr std::uint32_t magic = 0x53504347u;    // "GCPS"
constexpr std::uint32_t version = 1u;
constexpr std::uint32_t offset = PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE;

struct Record {
    std::uint32_t magic, version, size, crc;
    Settings settings;
};

std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

std::uint8_t page[FLASH_PAGE_SIZE];

void __no_inline_not_in_flash_func(writeLocked)() {
    const std::uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(offset, FLASH_SECTOR_SIZE);
    flash_range_program(offset, page, FLASH_PAGE_SIZE);
    picoface_flash_after_write();
    restore_interrupts(ints);
}

}  // namespace

bool loadSettings(Settings& s) {
    Record r;
    std::memcpy(&r, reinterpret_cast<const void*>(XIP_BASE + offset), sizeof r);
    if (r.magic != magic || r.version != version || r.size != sizeof(Settings)) return false;
    if (r.crc != crc32(reinterpret_cast<const std::uint8_t*>(&r.settings), sizeof(Settings))) return false;
    s = r.settings;
    return true;
}

void saveSettings(const Settings& s) {
    static_assert(sizeof(Record) <= FLASH_PAGE_SIZE, "one page");
    Record r{magic, version, sizeof(Settings), crc32(reinterpret_cast<const std::uint8_t*>(&s), sizeof(Settings)), s};
    std::memset(page, 0xFF, sizeof page);
    std::memcpy(page, &r, sizeof r);
    writeLocked();
}

}  // namespace prophet::flash
