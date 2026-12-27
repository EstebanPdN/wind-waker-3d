// The pace of the game.
//
// The upper screen shows 60 pictures a second. A step of the game lasts one of them (the logos, the movies) or two
// (everything else); of the two, the renderer makes the first from the step and the one before it.
#ifndef WW_PORT_FRAME_HPP
#define WW_PORT_FRAME_HPP

#include <cstdint>

namespace frame {

// Around everything the game draws in a step. How long the step lasts comes as the game has it: in ticks of the
// GameCube's clock or, when that is 0, in pictures of the television.
void begin(std::uint32_t ticks, unsigned pictures, std::uint32_t backColor);
void end();
float blocked();                                    // How long begin() had to wait for the renderer, in milliseconds
unsigned length();                                  // Of the step being drawn, in pictures of the screen: 1 or 2

void wait();                                        // At the end of the main loop: until the next step may start
void wait(std::uint32_t ticks, unsigned pictures);  // For as long as a step lasts

} // namespace frame

#endif // WW_PORT_FRAME_HPP
