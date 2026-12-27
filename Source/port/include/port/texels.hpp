// What an image of the game's files holds at a place, read by the CPU. The GameCube could move the coordinates of one
// image by the texels of another, pixel by pixel; the PICA cannot, so the port reads those texels itself and moves the
// coordinates at the vertices.
#ifndef WW_PORT_TEXELS_HPP
#define WW_PORT_TEXELS_HPP

#include "render/native_format.h"

namespace texels {

struct Texel { float grey, alpha; };  // 0 to 255

// Only grey images can be read: L4, L8, LA4, LA8.
bool readable(const native::Image& image);
// Between its texels as the GPU shows it; t grows downward, as in the game's files.
Texel at(const native::Image& image, float s, float t);

// The same in two parts, for many places with the same s.
struct Across {
    unsigned column[2];
    float part;
};
Across across(const native::Image& image, float s);
void at(const native::Image& image, const Across* places, unsigned count, float t, Texel* out);

} // namespace texels

#endif // WW_PORT_TEXELS_HPP
