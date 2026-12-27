#pragma once
// ETC1, the PICA's compressed colour format: 4x4 texels in 64 bits.
#include "model_file.hpp"
#include <cstdint>

namespace ww::convert {

// Texels in memory order (x + 4 * row). weight 0 leaves a texel out of the error (it is transparent).
std::uint64_t encodeEtc1(const Color8 (&texel)[16], const std::uint8_t (&weight)[16]);
void decodeEtc1(std::uint64_t block, Color8 (&texel)[16]);

} // namespace ww::convert
