// Grass, flowers, bushes and trees: small shapes many times over, in the light of the room they grow in. The links of a
// chain are drawn in the same way.
//
// A plant stays where it is; what moves is the way it leans. The game works out some dozens of matrices in each step and
// every plant takes one of them, so a field of hundreds needs only these for the picture between two steps.
#ifndef WW_PORT_PLANTS_HPP
#define WW_PORT_PLANTS_HPP

#include "d/d_kankyo.h"
#include "port/moving.hpp"
#include "port/parts.hpp"

#include <optional>

namespace plants {

// Which of the game's matrices a plant follows, now and a step ago.
class Lean {
public:
    // Once in each step, before it is drawn. Under zero: it stands still.
    void follow(int turn) { before_ = now_, now_ = std::int8_t(turn); }
    const float (*now(const moving::Turn* turns) const)[4] { return turns[now_].now(); }
    const float (*before(const moving::Turn* turns) const)[4] { return before_ < 0 ? nullptr : turns[before_].before(); }
private:
    std::int8_t now_ = -1, before_ = -1;
};

// What becomes of a leaf's edge.
extern const native::PixelState kCut;    // It ends where the image does
extern const native::PixelState kSoft;   // It mixes with what is behind it, from half on
extern const native::PixelState kFading; // All of it mixes with what is behind

// The image in a room's two colours, which each corner's tint mixes. fog: of a room; null: of the scene. In the step's
// memory; null when that is full.
const render::Surface* leaves(const native::PixelState& pixel, const native::Image* image, const dKy_tevstr_c* room, const dKy_tevstr_c* fog, u8 alpha = 255, bool grown = true);
// The spot of shade on the ground (part "plant_shade").
const render::Surface* shade(const dKy_tevstr_c* fog);

// Plants of one shape, in as few draws as it takes. The last ones are drawn when it goes.
class Row {
public:
    // block: how many matrices the step's memory gives at a time
    Row(const native::Model& shape, const render::Surface* surface, unsigned block = 60) : shape_(shape), surface_(surface), block_(block) {}
    ~Row() { draw(); }
    Row(const Row&) = delete;
    void add(const float (*now)[4], const float (*before)[4], const cXyz& place);
    // One that stands still
    void add(const float (*matrix)[4]) { add(matrix, nullptr, cXyz(0.0f, 0.0f, 0.0f)); }
private:
    void draw();
    const native::Model& shape_;
    const render::Surface* surface_;
    unsigned block_;
    std::optional<moving::Poses> poses_;
};

} // namespace plants

#endif // WW_PORT_PLANTS_HPP
