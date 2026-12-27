// The GameCube's picture on the 3DS's upper screen.
//
// The game measures its picture as the GameCube's frame buffer: 640 units wide, 480 high, from the upper left. The
// upper screen has 400 x 240 pixels: half as many rows, and a wider shape (5:3 where the television had 4:3).
//
//   Wide      the whole screen. The game's camera sees more at both sides and its displays move out to the new
//             edges; the game's code asks pc/pc_aspect.h for the places. The default.
//   Original  the 4:3 picture in the middle, 320 x 240 pixels, with black beside it.
#ifndef WW_PORT_PICTURE_HPP
#define WW_PORT_PICTURE_HPP

#include "render/render.hpp"

namespace picture {

enum class Shape { Wide, Original };
void setShape(Shape shape);         // Between two steps of the game
Shape shape();

// Both in the game's units.
void viewport(float left, float top, float width, float height);
void scissor(float left, float top, float width, float height);

// A copy of the whole picture or of a part (render::copyPicture), whose coordinates 0 to 1 cover it.
void copy(render::Copy copy, bool keep = false);
void copy(render::Copy copy, float left, float top, float width, float height, bool keep = false);
// The image that shows the last copy of its kind.
const native::Image* copied(render::Copy copy);
// Draws the last copy over a part of the picture, all or mixed with a colour (share: 0 the copy alone, 1 the colour
// alone). It changes viewport, scissor and plane: a 2D port has to be set again.
void show(render::Copy copy);
void show(render::Copy copy, float left, float top, float width, float height, const std::uint8_t (&color)[4], float share);
// How far away the picture is at a place (render::askDepth).
unsigned askDepth(float x, float y);

// Pixels of the screen for one unit of the game's picture.
float pixelsAcross();
float pixelsDown();

// The black beside the original's picture. Drawn last in every step; nothing in the wide shape.
void border();

} // namespace picture

#endif // WW_PORT_PICTURE_HPP
