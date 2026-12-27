#ifndef J2DPEN_H
#define J2DPEN_H

#include "JSystem/JUtility/JUTTexture.h"
#include "JSystem/JUtility/TColor.h"
#include "dolphin/mtx/mtx.h"

// What the 2D library draws with (written for this port).
//
// Panes, windows, letters and boxes all come down to quads. The pen knows how the next quads look and in which plane
// their corners lie, and gives them to the renderer. Quads that look alike and follow each other go out as one draw:
// a page of text is one.
class J2DPen {
public:
    // From the plane of the corners to the projection's.
    static void setMatrix(const Mtx mtx);
    static void resetMatrix();

    // The next quads have only the colours of their corners.
    static void setPlain(bool blend);

    // One image, or two mixed by weights (0: the first alone, 255: the second alone). Black and white are the
    // colours that stand for the image's 0 and 1. `corners`: times the colours of the corners.
    static void setImage(const ResTIMG* image, JUtility::TColor black, JUtility::TColor white, bool corners, bool blend);
    static void setImages(const ResTIMG* first, const ResTIMG* second, u8 colorWeight, u8 alphaWeight,
                          JUtility::TColor black, JUtility::TColor white, bool corners, bool blend);

    // Colours: upper left, upper right, lower right, lower left.
    static void drawQuad(f32 left, f32 top, f32 right, f32 bottom, f32 s0, f32 t0, f32 s1, f32 t1, const JUtility::TColor* color);
    // Corners and their places in the image in the same order.
    static void drawQuad(const f32 (*corner)[2], const f32 (*place)[2], const JUtility::TColor* color);
    // width: sixths of a unit; size: sixths of one of the GameCube's pixels.
    static void line(f32 x0, f32 y0, f32 x1, f32 y1, JUtility::TColor color0, JUtility::TColor color1, u8 width);
    static void point(f32 x, f32 y, JUtility::TColor color, u8 size);
};

#endif /* J2DPEN_H */
