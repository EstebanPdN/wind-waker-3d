// Shadows and light that lie on the ground.
//
// The game knows the ground as flat pieces of its collision, the picture shows another, finer ground close to them. The
// GameCube filled a box around the ground with a number in the picture's alpha, one box after another. Here a piece is
// drawn twice, both times over the same pixels: raised towards the eye, where it marks what lies behind it, and sunk
// away from it, where it paints what is marked and lies before it. What is painted lies between the two.
#ifndef WW_PORT_DECAL_HPP
#define WW_PORT_DECAL_HPP

#include "render/render.hpp"

namespace decal {

struct Corner { float x, y, z; float s, t; }; // In the world

class Pieces {
public:
    // Room for `triangles`; a piece with n corners takes n - 2. `aside`: everything lies this far beside its place, along
    // the ground, for soft edges out of several drawings.
    explicit Pieces(unsigned triangles, const float (&aside)[3] = {0, 0, 0});

    // A piece's corners in order around it. What lies no more than `above` over it and `below` under it, along
    // `normal`, is on it. `alpha` is for the marks' alpha test, `color` for the paint. `way`: how far it moved in the
    // last step. Nothing is drawn of a piece that shows the eye its back or its edge.
    void add(const Corner* corner, unsigned count, const float (&normal)[3], float above, float below, const float (&way)[3], std::uint8_t alpha, const std::uint8_t (&color)[4]);

    // In this order, after all pieces. The surfaces: marks from render::Marks::Set or Count, tested with
    // render::hand::NearerOrSame; paint with Clear or Uncount, tested with Farther. Neither writes depth.
    void mark(const render::Surface* surface) const;
    void paint(const render::Surface* surface) const;

    bool empty() const { return !count_; }

private:
    render::MovingVertex* mark_{};
    render::MovingVertex* paint_{};
    unsigned count_{}, room_{};      // Vertices
    const render::Pose* pose_{};
    float eye_[3]{}, aside_[3]{};    // From render::origin()
};

} // namespace decal

#endif // WW_PORT_DECAL_HPP
