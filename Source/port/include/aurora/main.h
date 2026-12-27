/*
 * aurora/main.h - the game's main() is not the program's entry point on the New 3DS.
 *
 * m_Do_main.cpp includes this header and defines main(); here that function becomes ww_game_main, which the
 * platform layer calls once the console's screens, heaps and disc image are ready (Source/platforms/3ds/main.cpp).
 */
#ifndef WW_AURORA_MAIN_H
#define WW_AURORA_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

int ww_game_main(int argc, char* argv[]);

#ifdef __cplusplus
}
#endif

#define main ww_game_main

#endif /* WW_AURORA_MAIN_H */
