// Where things the game draws by hand were one step ago, for the picture between two steps.
//
// The game gives each of them an address that stays the same from step to step: its matrix, its actor's place. A thing
// that was not there in the last step, or that jumped, just is where it is.
#ifndef WW_PORT_MOVING_HPP
#define WW_PORT_MOVING_HPP

#include "render/render.hpp"

namespace moving {

// A pose of one matrix, kept until the step has been drawn. `key`: the thing's address; its parts can take the
// addresses after it. Null when the step's memory is full.
const render::Pose* pose(const void* key, const float (*matrix)[4]);

// A pose with a matrix for each of several things, for render::copies().
class Poses {
public:
    explicit Poses(unsigned most);
    void add(const void* key, const float (*matrix)[4]);
    // The same for a thing whose matrices the game's code knows itself: now and a step ago (null: as now), both moved
    // by `place`.
    void add(const float (*now)[4], const float (*before)[4], const float (&place)[3]);
    bool full() const { return count_ == most_; }
    // Null when there is none. bent: coordinates made from places follow each thing's own matrix.
    const render::Pose* pose(bool bent = false) const;

private:
    render::Pose* pose_{};
    render::Matrix* now_{};
    render::Matrix* before_{};
    unsigned count_{}, most_{};
    bool moves_{};
};

// A matrix that the game works out anew in each step, and what it was in the step before. For matrices that many things
// share: a thing then needs no memory of its own.
class Turn {
public:
    void set(const float (*matrix)[4]); // Once or more often in a step: the last one counts
    const float (*now() const)[4] { return now_; }
    const float (*before() const)[4];   // Null: not known
private:
    float now_[3][4], before_[3][4];
    unsigned step_{};
    bool known_{};
};

// The matrices of things in a row that are set out anew in each step, as the links of a chain: each is known by its
// number.
class Links {
public:
    // Room for this step's matrices; null when the step's memory is full. Once a step.
    render::Matrix* next(unsigned most);
    // Of as many as were written.
    const render::Pose* pose(unsigned count);
private:
    render::Matrix* now_{};
    const render::Matrix* last_{};
    unsigned lastCount_{}, step_{};
};

struct Way { float x, y, z; };
// From where a place was one step ago to where it is.
Way way(const void* key, float x, float y, float z);

// The many small things of one effect: drops, flakes, clouds. It remembers where each was drawn last.
template <unsigned Count>
class Swarm {
public:
    // From where thing `number` was a step ago to its place now; asked for once in a step. What was not drawn in the
    // last step is new, and what came further than `most` units was put somewhere else: both just are where they are.
    render::Movement way(unsigned number, float x, float y, float z, float most) {
        Place& p = last_[number];
        const unsigned step = render::step();
        const float dx = x - p.x, dy = y - p.y, dz = z - p.z;
        const bool known = p.step + 1 == step && dx * dx + dy * dy + dz * dz <= most * most;
        p = {x, y, z, step};
        return known ? render::movement(dx, dy, dz) : render::Movement{};
    }

private:
    struct Place { float x, y, z; unsigned step; };
    Place last_[Count]{};
};

} // namespace moving

#endif // WW_PORT_MOVING_HPP
