#ifndef WW_RENDER_MIST_HPP
#define WW_RENDER_MIST_HPP

#include "render.hpp"

namespace render {
// A group of ordered, depth-independent weather sprites. Only the soft
// overlay can be filtered separately from the scene and the interface.
MovingVertex* mistQuads(const Surface* surface, unsigned count);
void directMist(bool direct); // Test plans can compare against the full-size draw.
}
#endif
