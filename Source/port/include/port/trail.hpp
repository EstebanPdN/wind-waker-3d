// The trail behind a sword or a boomerang: edges the blade passed, the newest first, joined to one sheet. An image says
// how dense it is, from its left end at the oldest edge on.
#ifndef WW_PORT_TRAIL_HPP
#define WW_PORT_TRAIL_HPP

#include "SSystem/SComponent/c_xyz.h"
#include "dolphin/gx/GXStruct.h"
#include "render/render.hpp"

namespace trail {

// top, root: the two ends of each edge, in the world. fresh: how many of the edges came in this step.
void draw(const native::Image* image, const GXColor& color, const cXyz* top, const cXyz* root, int edges, int fresh);

} // namespace trail

#endif // WW_PORT_TRAIL_HPP
