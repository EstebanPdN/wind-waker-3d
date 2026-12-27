#pragma once
// Reads of the disc's big-endian bytes. A file is untrusted input: every read is checked against its view, and
// a bad offset throws instead of reading outside.
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ww::convert {

using Bytes = std::vector<std::uint8_t>;

struct FormatError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct View {
    const std::uint8_t* data{};
    std::size_t size{};

    View() = default;
    View(const std::uint8_t* d, std::size_t n) : data(d), size(n) {}
    View(const Bytes& b) : data(b.data()), size(b.size()) {}

    void need(std::size_t offset, std::size_t length) const {
        if (offset > size || length > size - offset)
            throw FormatError("read of " + std::to_string(length) + " bytes at " + std::to_string(offset) +
                              " leaves a file part of " + std::to_string(size) + " bytes");
    }
    View sub(std::size_t offset, std::size_t length) const {
        need(offset, length);
        return {data + offset, length};
    }
    View from(std::size_t offset) const {
        need(offset, 0);
        return {data + offset, size - offset};
    }
    std::uint8_t u8(std::size_t o) const { need(o, 1); return data[o]; }
    std::int8_t s8(std::size_t o) const { return std::int8_t(u8(o)); }
    std::uint16_t u16(std::size_t o) const { need(o, 2); return std::uint16_t(data[o] << 8 | data[o + 1]); }
    std::int16_t s16(std::size_t o) const { return std::int16_t(u16(o)); }
    std::uint32_t u32(std::size_t o) const {
        need(o, 4);
        return std::uint32_t(data[o]) << 24 | std::uint32_t(data[o + 1]) << 16 | std::uint32_t(data[o + 2]) << 8 | data[o + 3];
    }
    float f32(std::size_t o) const { return std::bit_cast<float>(u32(o)); }
    std::string text(std::size_t o) const { // Up to the zero byte.
        std::string s;
        while (u8(o)) s.push_back(char(data[o++]));
        return s;
    }
    bool starts(const char* magic) const {
        const std::size_t n = std::strlen(magic);
        return size >= n && std::memcmp(data, magic, n) == 0;
    }
};

} // namespace ww::convert
