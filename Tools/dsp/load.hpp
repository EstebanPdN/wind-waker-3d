// Puts the sound chip's program into the memory of the emulated one.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

inline bool load(const char* name, std::uint8_t* memory) {
    std::FILE* f = std::fopen(name, "rb");
    if (!f) return false;
    std::vector<std::uint8_t> elf(4 << 20);
    elf.resize(std::fread(elf.data(), 1, elf.size(), f));
    std::fclose(f);
    const auto u = [&](std::uint32_t at) { std::uint32_t v; std::memcpy(&v, elf.data() + at, 4); return v; };
    // Test the exact packed component given to ndsp as well as the linker's ELF.
    const auto segment = [&](std::uint32_t from, std::uint32_t at, std::uint32_t size, bool data) {
        if (from > elf.size() || size > elf.size() - from || at > 0x40000 || size > 0x40000 - at) return false;
        std::memcpy(memory + (data ? 0x40000 : 0) + at, elf.data() + from, size);
        return true;
    };
    if (elf.size() >= 0x300 && !std::memcmp(elf.data() + 0x100, "DSP1", 4)) {
        const unsigned count = elf[0x10e];
        if (u(0x104) != elf.size() || !count || count > 10) return false;
        for (unsigned i = 0; i < count; ++i) {
            const unsigned h = 0x120 + i * 0x30, kind = elf[h + 15];
            if ((kind != 0 && kind != 2) || u(h + 4) >= 0x20000 || u(h) < 0x300 ||
                !segment(u(h), 2 * u(h + 4), u(h + 8), kind == 2)) return false;
        }
        return true;
    }
    if (elf.size() < 52 || std::memcmp(elf.data(), "\x7f" "ELF\1\1", 6)) return false;
    const std::uint32_t heads = u(28), count = u(44) & 0xffff;
    if (!count || heads > elf.size() || count > (elf.size() - heads) / 32) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t h = heads + i * 32;
        if (u(h) != 1) continue;
        const std::uint32_t from = u(h + 4), at = u(h + 8), size = u(h + 16);
        const bool data = at >= 0x10000000;
        if (!segment(from, data ? at - 0x10000000 : at, size, data)) return false;
    }
    return true;
}
