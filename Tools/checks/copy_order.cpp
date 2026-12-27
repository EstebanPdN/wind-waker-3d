// Exhaust the four-copy limit including CPU reads and intervening draws.
#include "device.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

int main() {
    using namespace render::device;
    unsigned merged=0;
    for (unsigned key=0;key<6*6*6*6;++key) {
        unsigned n=key;
        std::vector<unsigned> expected, actual;
        std::vector<Part> parts;
        for (int i=0;i<4;++i,n/=6) {
            unsigned op=n%6; // kNoCopy marks an intervening drawing.
            expected.push_back(op);
            if (!parts.empty() && parts.back().pairWith(op)) {
                assert((op==2 && parts.back().copy<2) || (op<2 && parts.back().copy==2));
                ++merged;
            } else parts.push_back({nullptr,0,op});
        }
        for (const auto& p : parts) {
            actual.push_back(p.copy);
            if (p.second!=kNoCopy) actual.push_back(p.second);
        }
        assert(actual==expected);
    }
    assert(merged>0);
    std::printf("1296 copy sequences preserved, %u adjacent colour/depth pairs.\n",merged);
}
