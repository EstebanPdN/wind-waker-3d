// The lower screen: a terminal like the one of the owner's Twilight Princess port (its runtime/dev_console.cpp),
// with the same tabs, colours and places.
//
//   STATS   speed, scene and memory of the running game
//   ZONES   every place of the game, to travel there
//   TEST    the automatic tour of the rooms (port/tour.hpp)
//   EXIT    touched twice, leaves the game
#ifndef WW_3DS_TERMINAL_HPP
#define WW_3DS_TERMINAL_HPP

namespace terminal {

void open();                         // The lower screen shows text
void print(const char* format, ...) __attribute__((format(printf, 1, 2))); // Before start(), and once the game has stopped
bool tap(int x, int y);
void finishLcd();
void exerciseDump();
bool readBottom(unsigned char* bgr);    // 320 x 240, bottom row first
void start();                        // From here on it shows its pages
void stop();                         // No longer
bool turn();                         // Between two steps of the game, after the buttons were read. True: leave the game

} // namespace terminal

#endif // WW_3DS_TERMINAL_HPP
