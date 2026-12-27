#include "port/decal.hpp"

namespace decal {

Pieces::Pieces(unsigned triangles, const float (&aside)[3]) : pose_(render::world()) {
    const auto& origin = render::origin();
    const auto& eye = render::eyePlace();
    for (unsigned i = 0; i < 3; ++i) eye_[i] = eye[i] - origin[i], aside_[i] = aside[i];
    mark_ = render::vertices<render::MovingVertex>(triangles * 3);
    paint_ = render::vertices<render::MovingVertex>(triangles * 3);
    room_ = mark_ && paint_ ? triangles * 3 : 0;
}

void Pieces::add(const Corner* corner, unsigned count, const float (&normal)[3], float above, float below, const float (&way)[3], std::uint8_t alpha, const std::uint8_t (&color)[4]) {
    if (count < 3 || count_ + 3 * (count - 2) > room_) return;
    const auto& origin = render::origin();
    const auto along = [&](float x, float y, float z) { return normal[0] * x + normal[1] * y + normal[2] * z; };
    const float ground = along(corner[0].x - origin[0], corner[0].y - origin[1], corner[0].z - origin[2]);
    const float height = along(eye_[0], eye_[1], eye_[2]) - ground; // Of the eye over the piece
    if (height < above + 1) return;

    float middle[5]{};
    for (unsigned i = 0; i < count; ++i) {
        const Corner& c = corner[i];
        const float v[5]{c.x - origin[0], c.y - origin[1], c.z - origin[2], c.s, c.t};
        for (unsigned k = 0; k < 5; ++k) middle[k] += v[k] / float(count);
    }
    const render::Movement moved = render::movement(way[0], way[1], way[2]);
    render::MovingVertex up[2], down[2]; // The first corner and the last one
    for (unsigned i = 0; i < count; ++i) {
        const Corner& c = corner[i];
        const float v[5]{c.x - origin[0], c.y - origin[1], c.z - origin[2], c.s, c.t};
        // The paint reaches a little further than the marks, so that none is left over.
        float w[5];
        for (unsigned k = 0; k < 5; ++k) w[k] = v[k] + (v[k] - middle[k]) * 0.02f;
        // Along the line from the eye through the corner, to the height over the ground.
        const auto place = [&](const float* p, float to) {
            const float at[3]{p[0] + aside_[0], p[1] + aside_[1], p[2] + aside_[2]};
            const float by = (height - to) / (height - (along(at[0], at[1], at[2]) - ground));
            return render::MovingVertex{eye_[0] + (at[0] - eye_[0]) * by, eye_[1] + (at[1] - eye_[1]) * by, eye_[2] + (at[2] - eye_[2]) * by, moved, p[3], p[4], {color[0], color[1], color[2], color[3]}};
        };
        render::MovingVertex a = place(v, above), b = place(w, -below);
        a.color[3] = alpha;
        if (!i) up[0] = a, down[0] = b;
        else if (i > 1) {
            mark_[count_] = up[0], mark_[count_ + 1] = up[1], mark_[count_ + 2] = a;
            paint_[count_] = down[0], paint_[count_ + 1] = down[1], paint_[count_ + 2] = b;
            count_ += 3;
        }
        up[1] = a, down[1] = b;
    }
}

void Pieces::mark(const render::Surface* surface) const {
    if (count_) render::batch(surface, pose_, render::Primitive::Triangles, mark_, count_);
}
void Pieces::paint(const render::Surface* surface) const {
    if (count_) render::batch(surface, pose_, render::Primitive::Triangles, paint_, count_);
}

} // namespace decal
