// The game's own model library (Source/game, J3D) on converted models, without the rest of the game: what an actor
// does with its model in one step.
#ifndef WW_VIEWER_LIBRARY_HPP
#define WW_VIEWER_LIBRARY_HPP

#include "render/render.hpp"

namespace viewer::library {

struct Object;

void start();
// `model` and `animation` (may be null) are files in linear memory that stay there.
Object* make(const void* model, const void* animation);
// Takes what earlier steps entered out of the lists.
void beginStep(const render::Matrix& view, const float* lightPlace);
void update(Object& object, const render::Matrix& root, float frame);
void draw();
unsigned frames(const Object& object); // Of its animation

} // namespace viewer::library

#endif // WW_VIEWER_LIBRARY_HPP
