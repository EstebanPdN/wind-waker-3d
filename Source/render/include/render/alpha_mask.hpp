// A four-stage threshold mask, used for example by the barrier in Hyrule.
#pragma once
#include "render/parameters.hpp"

namespace native {

// The first stage adds two texels, saturates, then multiplies by A1.
// Its alpha cannot exceed A1. The second subtracts A2 from that alpha
// into red. If this is zero, doubling red and multiplying by the buffered
// alpha in the last two stages can only give zero. Check the compiled
// operands, since the same textures can be used with different formulas.
constexpr bool emptyAlphaMask(const Look& look, const Registers& colors) {
    if (look.stageCount != 4) return false;
    const auto& s = look.stage;
    if ((s[0].combiner >> 16) != 9 || (s[0].scale >> 16) ||
        (s[0].source >> 24) != 14 || (s[0].operand >> 20) ||
        s[0].constant[3] != P_Color + 7) return false;
    if ((s[1].combiner & 15) != 5 || (s[1].source & 255) != 0xEF ||
        (s[1].operand & 255) != 0x22 || s[1].constant[3] != P_Color + 11) return false;
    if ((s[2].combiner >> 16) != 2 || (s[2].source >> 16 & 255) != 0xFF ||
        (s[2].operand >> 12 & 255) != 0x22) return false;
    if ((s[3].combiner >> 16) != 1 || (s[3].source >> 20 & 15) != 15 ||
        (s[3].operand >> 16 & 15)) return false;
    return std::uint8_t(colors.color[1][3]) <= std::uint8_t(colors.color[2][3]);
}

} // namespace native
