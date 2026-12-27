// For a test build (WW_CHECK_PAIRS): do two lists make the GPU do the same? Each is carried out up to its next drawing, then
// everything the drawing depends on is compared. render.cpp gives it a step's lists as Painter::paintBoth() and as
// Painter::paint() write them.
#ifdef WW_CHECK_PAIRS
#include "check_lists.hpp"

#include <cstdio>
#include <cstdlib>

namespace render {
namespace {

struct Machine {
    const u32 *at, *end;
    u32 reg[0x300]{};
    u32 rows[96][4]{};               // Of the vertex program, w to x as they are sent
    u32 fixed[16][3]{};
    unsigned row{}, part{}, slot{}, fixedPart{};

    void write(unsigned r, unsigned mask, u32 value) {
        if (r >= 0x300) return;
        u32 bits = 0;
        for (unsigned b = 0; b < 4; ++b) if (mask >> b & 1) bits |= 255u << 8 * b;
        reg[r] = (reg[r] & ~bits) | (value & bits);
        if (r == reg::FloatIndex) row = value & 127, part = 0;
        else if (r >= reg::FloatData && r < reg::FloatData + 8) {
            if (row < 96) rows[row][part] = value;
            if (++part == 4) part = 0, ++row;
        } else if (r == reg::FixedIndex) slot = value & 15, fixedPart = 0;
        else if (r >= reg::FixedData && r < reg::FixedData + 3) {
            fixed[slot][fixedPart] = value;
            if (++fixedPart == 3) fixedPart = 0, ++slot;
        }
    }
    bool drawing() {                 // Goes on to the next one
        while (at < end) {
            const u32 value = at[0], head = at[1], r = head & 0xFFFF, mask = head >> 16 & 15, further = head >> 20 & 255;
            write(r, mask, value);
            for (u32 i = 0; i < further; ++i) write(head >> 31 ? r + 1 + i : r, mask, at[2 + i]);
            at += 2 + further + (further & 1);
            if (r == reg::DrawArrays || r == reg::DrawElements) return true;
        }
        return false;
    }
};

// Not of a drawing: how values are sent, and the places where lists end.
bool passing(unsigned r) {
    return r == reg::Finalize || r == reg::PictureInvalidate || r == reg::PictureFlush || (r >= reg::FixedIndex && r < reg::FixedIndex + 4) ||
           (r >= reg::FloatIndex && r <= reg::FloatData + 8) || r == reg::EarlyDepthClear;
}
constexpr u32 kStretched = 32;

} // namespace

// Equal lists can both be wrong. The first draw on the LCD target must
// clear it without inheriting the scissor from any of the shadow maps.
bool clearsScreen(const u32* words, std::size_t count, u32 colorAddress) {
    Machine m{};
    m.at = words;
    m.end = words + count;
    while (m.drawing()) {
        if (m.reg[reg::DepthPlace + 1] != colorAddress >> 3) continue;
        return !m.reg[reg::ScissorMode] && !m.reg[reg::ViewportPlace] &&
               !m.reg[reg::DepthMapScale] && (m.reg[reg::DepthColorMask] & 0x1F00) == 0x1F00;
    }
    return false;
}

ListsDiffer compareLists(const u32* one, std::size_t oneCount, const u32* two, std::size_t twoCount, char* line, std::size_t size) {
    ListsDiffer d;
    auto* a = static_cast<Machine*>(std::calloc(2, sizeof(Machine)));
    if (!a) return d;
    Machine* b = a + 1;
    a->at = one, a->end = one + oneCount;
    b->at = two, b->end = two + twoCount;
    const auto note = [&](const char* what, unsigned n, u32 x, u32 y) {
        if (!d.different++) std::snprintf(line, size, "drawing %u of %zu words: %s %x is %08lx, not %08lx", d.drawings, twoCount, what, n, (unsigned long)x, (unsigned long)y);
    };
    for (;;) {
        const bool more = a->drawing();
        if (more != b->drawing()) { note("the end", 0, more, !more); break; }
        if (!more) break;
        const bool stretched = (a->reg[reg::Bools] ^ b->reg[reg::Bools]) == kStretched && a->reg[reg::Bools] & kStretched;
        d.stretched += stretched;
        for (unsigned r = 0; r < 0x300; ++r) {
            if (a->reg[r] == b->reg[r] || passing(r) || (stretched && (r == reg::Bools || r == reg::VertexEntry))) continue;
            note("register", r, a->reg[r], b->reg[r]);
        }
        for (unsigned r = 0; r < 96; ++r)
            for (unsigned k = 0; k < 4; ++k)
                if (a->rows[r][k] != b->rows[r][k]) note("row", r * 4 + k, a->rows[r][k], b->rows[r][k]);
        for (unsigned r = 0; r < 16; ++r)
            for (unsigned k = 0; k < 3; ++k)
                if (a->fixed[r][k] != b->fixed[r][k]) note("fixed value", r * 4 + k, a->fixed[r][k], b->fixed[r][k]);
        ++d.drawings;
    }
    std::free(a);
    return d;
}

// Whether every drawing of `some` lies within one of `all`, in the same order. Counts those that do not.
unsigned missingDrawings(const u32* some, std::size_t someCount, const u32* all, std::size_t allCount) {
    auto* a = static_cast<Machine*>(std::calloc(2, sizeof(Machine)));
    if (!a) return 0;
    Machine* b = a + 1;
    a->at = some, a->end = some + someCount;
    b->at = all, b->end = all + allCount;
    unsigned missing = 0;
    bool there = b->drawing();
    while (a->drawing()) {
        const u32 from = a->reg[reg::IndexBuffer], to = from + 2 * a->reg[reg::VertexCount];
        const auto holds = [&](const Machine& m) {
            const u32 first = m.reg[reg::IndexBuffer];
            return m.reg[reg::VertexBuffer0] == a->reg[reg::VertexBuffer0] && first <= from && first + 2 * m.reg[reg::VertexCount] >= to;
        };
        Machine* const kept = static_cast<Machine*>(std::malloc(sizeof(Machine)));
        if (!kept) break;
        *kept = *b;
        const bool keptThere = there;
        while (there && !holds(*b)) there = b->drawing();
        if (!there) ++missing, *b = *kept, there = keptThere;
        std::free(kept);
    }
    std::free(a);
    return missing;
}

} // namespace render
#endif
