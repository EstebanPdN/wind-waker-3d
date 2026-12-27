#pragma once
// The disc's image formats: sizes and decoding to plain RGBA.
#include "bytes.hpp"
#include "model_file.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ww::convert {

inline std::uint16_t levelSize(std::uint16_t size, unsigned level) { return std::uint16_t(std::max(1, size >> level)); }
bool usesPalette(std::uint8_t format);
std::size_t levelBytes(std::uint8_t format, std::uint16_t width, std::uint16_t height);
const char* formatName(std::uint8_t format);

struct Pixels {
    std::uint16_t width{}, height{};
    std::vector<Color8> at; // Rows from the top
};
Pixels decode(const Image& image, unsigned level = 0);

} // namespace ww::convert
