#pragma once
#include <cstdint>

namespace ww::convert {
// The program layout changes independently in several sections. Only translate
// known array ranges. Tools/convert/check_layout.py checks every reference.
constexpr std::uint32_t europeanAddress(std::uint32_t usa) {
    if (usa == 0x8033c6c0 || usa == 0x8033c700) return usa + 0x5980;
    if (usa == 0x8033c960) return usa + 0x6340;
    if (usa >= 0x8036ca40 && usa <= 0x8038b880) return usa + 0x6ce0;
    if (usa >= 0x803f6208 && usa <= 0x803f6260) return usa + 0x7800;
    return 0;
}
}
