/*
 * pc_aspect.h - the picture's shape, for the game's own code.
 *
 * The game was made for a 4:3 television. Every number of it that depends on that shape (the camera's view, the
 * edges of the 2D screen, the places of hearts, buttons and map) has a second value for a wider picture, from the
 * community's 16:9 code for the GameCube executable; the shared sources ask for them here.
 *
 * The 3DS's upper screen is 5:3 and its pixels are square. A television's were not: the GameCube sent its 640 columns
 * to a part of the line that is 1.25 times as wide as the picture is high, and the game makes up for it - its camera
 * sees 1.28 times as far to the side as up, its 2D screen counts 659 across and 524 down. Shown on square pixels as
 * a plain 4:3 picture, everything is four to five per cent too wide. Here a round thing has to be round: the camera
 * sees exactly 5:3, and the 2D screen counts as many units across a pixel as down it, 873 by 524. That lies 0.93 of
 * the way from the 4:3 numbers to the 16:9 ones, and all other numbers are taken from the same place between the two.
 *
 * port/picture.hpp chooses the shape and places the picture on the screen.
 */
#ifndef PC_ASPECT_H
#define PC_ASPECT_H

#ifdef __cplusplus
extern "C" {
#endif

#define PC_ASPECT_WIDE_STEP ((400.0f * 524.0f / 240.0f - 659.0f) / (890.0f - 659.0f))

extern float pcAspectStep; /* 0: the original's picture, PC_ASPECT_WIDE_STEP: the whole screen */

static inline float pc_aspect_t(void) {
    return pcAspectStep;
}
static inline int pc_aspect_wide(void) {
    return pcAspectStep != 0.0f;
}
/* Width by height of the picture as it is seen. */
static inline float pc_aspect_ratio(void) {
    return pc_aspect_wide() ? 5.0f / 3.0f : 4.0f / 3.0f;
}
/* How far the camera sees to the side, for the same picture height: 1 is the original. */
static inline float pc_aspect_wider(void) {
    return pc_aspect_wide() ? (5.0f / 3.0f) / (4.0f / 3.0f * 0.96f) : 1.0f;
}
static inline float pc_aspect_lerp(float v43, float v169) {
    return v43 + (v169 - v43) * pcAspectStep;
}
/* The 2D screen of m_Do_graphic: the orthographic view -9..650, or -123..767 at 16:9. */
static inline float pc_aspect_2d_left(void) {
    return pc_aspect_lerp(-9.0f, -123.0f);
}
static inline float pc_aspect_2d_right(void) {
    return pc_aspect_lerp(650.0f, 767.0f);
}
/* Where on the 2D screen a place lies that mDoLib_project() found: it counts 640 across the picture in any shape. */
static inline float pc_aspect_2d_x(float projected) {
    return 320.0f + (projected - 320.0f) * (pc_aspect_2d_right() - pc_aspect_2d_left()) / 659.0f;
}
/* How far the displays move out to each side. */
static inline float pc_aspect_hud_shift(void) {
    return pc_aspect_lerp(0.0f, 114.0f);
}

#ifdef __cplusplus
}
#endif

#endif /* PC_ASPECT_H */
