// Flags, sails, capes and curtains: sheets of points that the game moves itself.
//
// The game keeps the places of a sheet's points and a normal for each. The light on every point is worked out here: it
// says where the point lies on the ramp between light and shade (Cloth.arc's clothtoon). The back goes along in the
// same draw, its triangles and its normals turned round.
#ifndef WW_PORT_CLOTH_HPP
#define WW_PORT_CLOTH_HPP

#include "d/d_kankyo.h"
#include "port/parts.hpp"
#include "render/render.hpp"

namespace cloth {

struct Points {
    const cXyz* place;
    const cXyz* before;              // Where they were one step ago. Null: they did not move in this step
    const cXyz* normal;              // Null: no light
};

// Which points the triangles join, and the place of each corner on the image.
class Net {
public:
    // One of the original's own drawings (port/parts.hpp).
    explicit Net(const native::Model& part);
    // Columns x rows points, row after row. The image covers them so many times from the first point to the last.
    Net(unsigned columns, unsigned rows, float across = 1, float down = 1);

    unsigned corners() const { return corners_; }
    unsigned indices() const { return indices_; }
    unsigned point(unsigned corner) const { return source_ ? source_[corner].position : corner; }
    void place(unsigned corner, float& s, float& t) const;
    void triangles(std::uint16_t* index) const;

private:
    unsigned corners_{}, indices_{};
    const native::SourceIndex* source_{};
    const std::uint16_t* index_{};
    const std::uint8_t* place_{};
    unsigned stride_{};
    bool floats_{};
    unsigned columns_{};
    float s_{}, t_{};                // One of the file's shorts; or from one point to the next
};

// The sheet's corners for the renderer, valid in this step. The light lies in the colour's red and green and, as a
// place on the ramp, in the second coordinates.
struct Sheet {
    render::MovingVertex2* corner{}; // Those of the back, when it is wanted, follow those of the front
    const std::uint16_t* index{};
    unsigned indices{};
    void draw(const render::Surface* surface, const render::Pose* pose) const { render::batch(surface, pose, corner, index, indices); }
};
// The lights stand in the world; null: that one is out.
Sheet sheet(const Net& net, const Points& points, const float (*toWorld)[4], const render::Light* sun, const render::Light* lamp, bool back);

// ---- In the colours of its actor: shade C0, light C1, and C2 where a lamp shines ----

struct Kind {
    native::PixelState pixel;
    bool fades = false;              // The image's alpha times C0's
    bool lampFills = false;          // In a lamp's light the original takes the alpha of the wrong image: what the
                                     // sheet's own image cuts away shows again
};
extern const Kind kCut;              // The image cuts the sheet out
extern const Kind kCutLampFills;
extern const Kind kGhostly;          // The same, fading with C0's alpha
extern const Kind kFading;           // A whole sheet that fades with C0's alpha
extern const Kind kWhole;

// key: the thing's address (port/moving.hpp).
void draw(const Kind& kind, const Net& net, const Points& points, const float (*toWorld)[4], const void* key, const dKy_tevstr_c* tevstr, const native::Image* image, const native::Image* ramp, bool back = true);

} // namespace cloth

#endif // WW_PORT_CLOTH_HPP
