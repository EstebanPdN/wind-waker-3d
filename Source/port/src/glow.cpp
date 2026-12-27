#include "port/glow.hpp"

#include "port/moving.hpp"
#include "port/parts.hpp"
#include "render/hand.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace glow {
namespace {

using namespace render::hand;

constexpr float kNear = 2;               // Units: further than any corner of the plane where the eye's view begins
constexpr unsigned kMarks = 8;

constexpr native::Look kColor = look({{keep(Fixed), keep(Fixed), C0}});
constexpr native::PixelState into(native::PixelState p, bool alpha) {
    if (alpha) p.depth = (p.depth & ~native::kWriteColor) | native::kWriteAlpha;
    return p;
}
constexpr render::Surface kFar = marked(surface(kColor, unseen({FartherOrSame, false}, native::Cull::Front)), render::Marks::Set);
constexpr render::Surface kNearSide[2]{marked(surface(kColor, into(pixels(Added, DepthTested, native::Cull::Back), false)), render::Marks::Clear),
                                       marked(surface(kColor, into(pixels(Added, DepthTested, native::Cull::Back), true)), render::Marks::Clear)};
constexpr render::Surface kInside[2]{surface(kColor, into(pixels(Added, {FartherOrSame, false}, native::Cull::Front), false)),
                                     surface(kColor, into(pixels(Added, {FartherOrSame, false}, native::Cull::Front), true))};
constexpr render::Surface kBefore[2]{surface(kColor, into(pixels(Added, DepthTested, native::Cull::Back), false)),
                                     surface(kColor, into(pixels(Added, DepthTested, native::Cull::Back), true))};

struct Corners { const std::uint8_t* first; unsigned stride, count; };
Corners cornersOf(const native::Model& m) { // Of the first copy
    const native::Shape& s = parts::shape(m);
    const unsigned copies = s.matrixKind == 3 ? native::kGroupMatrices : 1;
    return {reinterpret_cast<const std::uint8_t*>(&m) + s.vertices, s.stride, unsigned(s.vertexCount) / copies};
}
const float* corner(const Corners& c, unsigned i) { return reinterpret_cast<const float*>(c.first + i * c.stride); }

struct Ball { float middle[3], radius; }; // Around the body, in its own space
const Ball& ballOf(const native::Model& m) {
    static struct { const native::Model* model; Ball ball; } known[8];
    unsigned at = 0;
    while (at < 7 && known[at].model && known[at].model != &m) ++at;
    if (known[at].model == &m) return known[at].ball;
    const Corners c = cornersOf(m);
    float low[3]{1e30f, 1e30f, 1e30f}, high[3]{-1e30f, -1e30f, -1e30f};
    for (unsigned i = 0; i < c.count; ++i)
        for (unsigned k = 0; k < 3; ++k) low[k] = std::min(low[k], corner(c, i)[k]), high[k] = std::max(high[k], corner(c, i)[k]);
    Ball b{};
    for (unsigned k = 0; k < 3; ++k) b.middle[k] = (low[k] + high[k]) / 2;
    float most = 0;
    for (unsigned i = 0; i < c.count; ++i) {
        float d = 0;
        for (unsigned k = 0; k < 3; ++k) d += (corner(c, i)[k] - b.middle[k]) * (corner(c, i)[k] - b.middle[k]);
        most = std::max(most, d);
    }
    b.radius = std::sqrt(most);
    known[at] = {&m, b};
    return known[at].ball;
}

// Whether the eye is in the body or so close to it that its near side would be cut open. `m` leads to the eye's place
// as zero.
bool around(const native::Model& body, const float (&m)[3][4]) {
    const Corners c = cornersOf(body);
    const std::uint16_t* index = parts::indices(body);
    constexpr unsigned kMost = 128;
    if (!c.count || c.count > kMost) return false;
    float place[kMost][3];
    for (unsigned i = 0; i < c.count; ++i)
        for (unsigned r = 0; r < 3; ++r) place[i][r] = m[r][0] * corner(c, i)[0] + m[r][1] * corner(c, i)[1] + m[r][2] * corner(c, i)[2] + m[r][3];
    const unsigned triangles = parts::shape(body).indexCount / 3 / (parts::shape(body).matrixKind == 3 ? native::kGroupMatrices : 1);
    for (unsigned t = 0; t < triangles; ++t, index += 3) {
        const float* a = place[index[0]];
        float u[3], v[3];
        for (unsigned k = 0; k < 3; ++k) u[k] = place[index[1]][k] - a[k], v[k] = place[index[2]][k] - a[k];
        // Seen from outside the corners go round clockwise: this points outward
        const float n[3]{v[1] * u[2] - v[2] * u[1], v[2] * u[0] - v[0] * u[2], v[0] * u[1] - v[1] * u[0]};
        const float outside = -(n[0] * a[0] + n[1] * a[1] + n[2] * a[2]); // The eye's height over the side, times n's length
        if (outside > 0 && outside * outside > kNear * kNear * (n[0] * n[0] + n[1] * n[1] + n[2] * n[2])) return false;
    }
    return true;
}

const render::Surface* colored(render::Surface s, std::uint32_t color, unsigned mark) {
    for (unsigned i = 0; i < 4; ++i) s.colors.color[0][i] = std::int16_t(color >> (8 * i) & 0xFF);
    s.mark = std::uint8_t(mark);
    return render::keepSurface(s);
}

} // namespace

void Bodies::put(const native::Model& body, const void* key, const float (*matrix)[4], const std::uint8_t (&color)[4], bool behind) {
    if (!body.shapeCount) return;
    std::uint32_t c = 0;
    for (unsigned i = 0; i < 4; ++i) c |= std::uint32_t(color[i]) << (8 * i);
    if (!(into_ == Into::Alpha ? c >> 24 : c & 0xFFFFFF)) return;
    if (count_ == kMost) draw();

    Body& b = body_[count_++];
    b.model = &body, b.key = key, b.matrix = matrix, b.color = c, b.way = Body::Behind;
    if (behind) return;

    const auto& eye = render::eyePlace();
    float m[3][4];
    std::memcpy(m, matrix, sizeof m);
    for (unsigned r = 0; r < 3; ++r) m[r][3] -= eye[r];
    const Ball& ball = ballOf(body);
    float far = 0, size = 0;             // Both squared
    for (unsigned r = 0; r < 3; ++r) b.to[r] = m[r][0] * ball.middle[0] + m[r][1] * ball.middle[1] + m[r][2] * ball.middle[2] + m[r][3], far += b.to[r] * b.to[r];
    for (unsigned k = 0; k < 3; ++k) size = std::max(size, m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k]);
    const float radius = std::sqrt(size) * ball.radius, distance = std::sqrt(far);
    b.way = Body::Marked;
    b.sine = 1, b.cosine = 0;
    if (distance <= radius + kNear) {
        if (around(body, m)) b.way = Body::Around;
    } else {
        b.sine = radius / distance;
        b.cosine = std::sqrt(1 - b.sine * b.sine);
    }
    if (distance > 0) for (float& x : b.to) x /= distance;
}

void Bodies::add(const native::Model& body, const void* key, const float (*matrix)[4], const std::uint8_t (&color)[4]) { put(body, key, matrix, color, false); }
void Bodies::addBehind(const native::Model& body, const void* key, const float (*matrix)[4], const std::uint8_t (&color)[4]) { put(body, key, matrix, color, true); }

void Bodies::draw() {
    const unsigned alpha = into_ == Into::Alpha;
    std::uint8_t left[kMost];
    unsigned waiting = count_;
    for (unsigned i = 0; i < count_; ++i) left[i] = std::uint8_t(i);
    count_ = 0;

    // What needs no mark goes out at once, equal ones together.
    for (const Body::Way way : {Body::Around, Body::Behind}) {
        for (unsigned i = 0; i < waiting;) {
            const Body& first = body_[left[i]];
            if (first.way != way) { ++i; continue; }
            moving::Poses poses(waiting - i);
            unsigned kept = i;
            for (unsigned k = i; k < waiting; ++k) {
                const Body& b = body_[left[k]];
                if (b.way == way && b.model == first.model && b.color == first.color) poses.add(b.key, b.matrix);
                else left[kept++] = left[k];
            }
            waiting = kept;
            render::copies(colored((way == Body::Around ? kInside : kBefore)[alpha], first.color, 0), poses.pose(), *first.model);
        }
    }

    while (waiting) {
        struct Layer { std::uint8_t member[kMost]; unsigned count; const render::Pose* pose; } layer[kMarks];
        unsigned layers = 0, kept = 0;
        for (unsigned i = 0; i < waiting; ++i) {
            const Body& b = body_[left[i]];
            const auto apart = [&](const Body& o) { // On the screen
                const float cosine = b.cosine * o.cosine - b.sine * o.sine;
                return b.sine * o.cosine + b.cosine * o.sine > 0 && b.to[0] * o.to[0] + b.to[1] * o.to[1] + b.to[2] * o.to[2] < cosine;
            };
            unsigned l = 0;
            for (; l < layers; ++l) {
                const Body& o = body_[layer[l].member[0]];
                if (o.model != b.model || o.color != b.color) continue;
                unsigned k = 0;
                while (k < layer[l].count && apart(body_[layer[l].member[k]])) ++k;
                if (k == layer[l].count) break;
            }
            if (l == kMarks) { left[kept++] = left[i]; continue; } // For the next round
            if (l == layers) layer[layers++].count = 0;
            layer[l].member[layer[l].count++] = left[i];
        }
        waiting = kept;
        for (unsigned l = 0; l < layers; ++l) {
            moving::Poses poses(layer[l].count);
            for (unsigned k = 0; k < layer[l].count; ++k) poses.add(body_[layer[l].member[k]].key, body_[layer[l].member[k]].matrix);
            layer[l].pose = poses.pose();
            render::copies(colored(kFar, 0, l), layer[l].pose, *body_[layer[l].member[0]].model);
        }
        for (unsigned l = 0; l < layers; ++l) {
            const Body& b = body_[layer[l].member[0]];
            render::copies(colored(kNearSide[alpha], b.color, l), layer[l].pose, *b.model);
        }
    }
}

} // namespace glow
