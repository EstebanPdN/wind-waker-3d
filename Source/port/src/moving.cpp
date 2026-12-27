#include "port/moving.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace moving {
namespace {

constexpr float kJump = 500;         // Units in a step: further is no movement but another place

struct Known {
    const void* key;
    unsigned step;                   // Last seen in it
    struct Matrices { const render::Matrix* now; const render::Matrix* before; }; // In the steps' memory
    struct Places { float now[3]; Way way; };
    union {
        Matrices matrix;
        Places place;
    };
};
constexpr unsigned kBits = 10, kPlaces = 1u << kBits, kTries = 12;
Known gKnown[kPlaces];

enum class Seen { Never, LastStep, ThisStep };
struct Found { Known* known; Seen seen; };
// The thing's own place in the table, or one that nothing needs any more.
Found find(const void* key) {
    const unsigned now = render::step();
    unsigned at = unsigned(std::uintptr_t(key) * 2654435761u) >> (32 - kBits);
    Known* old = nullptr;
    for (unsigned i = 0; i < kTries; ++i, at = (at + 1) % kPlaces) {
        Known& k = gKnown[at];
        if (k.key == key) return {&k, k.step == now ? Seen::ThisStep : k.step + 1 == now ? Seen::LastStep : Seen::Never};
        if (!old && (!k.key || k.step + 1 < now)) old = &k;
    }
    if (old) old->key = key;
    return {old, Seen::Never};
}

bool near(float x, float y, float z) { return x * x + y * y + z * z < kJump * kJump; }

// The place halfway between two turned matrices is smaller than both: by the cosine of half the angle. What turns by more
// than 45 degrees in a step (a ball of light is given a new angle by chance in every one) is not turned halfway.
bool turned(const render::Matrix& a, const render::Matrix& b) {
    for (unsigned k = 0; k < 3; ++k) {
        float along = 0, one = 0, other = 0;
        for (unsigned r = 0; r < 3; ++r) along += a.m[r][k] * b.m[r][k], one += a.m[r][k] * a.m[r][k], other += b.m[r][k] * b.m[r][k];
        if (along < 0 || 2 * along * along < one * other) return true;
    }
    return false;
}

// Where the thing was a step ago; null: not known. `now` holds its matrix and stays until the step has been drawn.
const render::Matrix* before(const void* key, const render::Matrix& now) {
    const Found f = find(key);
    if (!f.known) return nullptr;
    Known::Matrices& m = f.known->matrix;
    // Drawn a second time in this step, or another thing at the same address
    if (f.seen == Seen::ThisStep) return std::memcmp(m.now, &now, sizeof now) ? nullptr : m.before;
    const render::Matrix* last = f.seen == Seen::LastStep ? m.now : nullptr;
    if (last && !near(now.m[0][3] - last->m[0][3], now.m[1][3] - last->m[1][3], now.m[2][3] - last->m[2][3])) last = nullptr;
    if (last && turned(now, *last)) last = nullptr;
    f.known->step = render::step();
    m = {&now, last};
    return last;
}

} // namespace

const render::Pose* pose(const void* key, const float (*matrix)[4]) {
    struct Kept { render::Pose pose; render::Matrix matrix; };
    auto* kept = render::keep<Kept>();
    if (!kept) return nullptr;
    std::memcpy(kept->matrix.m, matrix, sizeof kept->matrix.m);
    kept->pose = {&kept->matrix, before(key, kept->matrix), nullptr, 1, false, false, 0, 0};
    return &kept->pose;
}

Poses::Poses(unsigned most) {
    pose_ = render::keep<render::Pose>();
    now_ = render::keep<render::Matrix>(2 * most);
    if (!pose_ || !now_) return;
    before_ = now_ + most;
    most_ = most;
}

void Poses::add(const void* key, const float (*matrix)[4]) {
    if (count_ == most_) return;
    render::Matrix& now = now_[count_];
    std::memcpy(now.m, matrix, sizeof now.m);
    const render::Matrix* last = before(key, now);
    moves_ |= last != nullptr;
    before_[count_++] = last ? *last : now;
}

void Poses::add(const float (*now)[4], const float (*before)[4], const float (&place)[3]) {
    if (count_ == most_) return;
    const auto put = [&](render::Matrix& to, const float (*from)[4]) {
        std::memcpy(to.m, from, sizeof to.m);
        for (unsigned i = 0; i < 3; ++i) to.m[i][3] += place[i];
    };
    put(now_[count_], now);
    if (before) put(before_[count_], before);
    else before_[count_] = now_[count_];
    moves_ |= before != nullptr;
    ++count_;
}

const render::Pose* Poses::pose(bool bent) const {
    if (!count_) return nullptr;
    *pose_ = {now_, moves_ ? before_ : nullptr, nullptr, std::uint16_t(count_), false, bent, 0, 0};
    return pose_;
}

void Turn::set(const float (*matrix)[4]) {
    const unsigned step = render::step();
    if (step_ != step) {
        known_ = step_ + 1 == step && step_;
        if (known_) std::memcpy(before_, now_, sizeof before_);
        step_ = step;
    }
    std::memcpy(now_, matrix, sizeof now_);
}

const float (*Turn::before() const)[4] { return known_ && step_ == render::step() ? before_ : nullptr; }

render::Matrix* Links::next(unsigned most) {
    if (step_ + 1 != render::step() || !step_) lastCount_ = 0;
    step_ = render::step();
    last_ = now_;
    return now_ = render::keep<render::Matrix>(most);
}

const render::Pose* Links::pose(unsigned count) {
    const unsigned known = std::min(last_ ? lastCount_ : 0, count);
    lastCount_ = now_ ? count : 0;
    if (!now_ || !count) return nullptr;
    const render::Matrix* before = known ? last_ : nullptr;
    if (known && known < count) { // The row has grown: the new ones are just there
        auto* const all = render::keep<render::Matrix>(count);
        if (all) {
            std::memcpy(all, last_, known * sizeof *all);
            std::memcpy(all + known, now_ + known, (count - known) * sizeof *all);
        }
        before = all;
    }
    auto* const pose = render::keep<render::Pose>();
    if (pose) *pose = {now_, before, nullptr, std::uint16_t(count), false, false, 0, 0};
    return pose;
}

Way way(const void* key, float x, float y, float z) {
    const Found f = find(key);
    if (!f.known) return {};
    Known::Places& p = f.known->place;
    if (f.seen == Seen::ThisStep) return x == p.now[0] && y == p.now[1] && z == p.now[2] ? p.way : Way{};
    Way w{};
    if (f.seen == Seen::LastStep && near(x - p.now[0], y - p.now[1], z - p.now[2])) w = {x - p.now[0], y - p.now[1], z - p.now[2]};
    f.known->step = render::step();
    p = {{x, y, z}, w};
    return w;
}

} // namespace moving
