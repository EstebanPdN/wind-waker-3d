// Plays by itself, for the tests: Link is seen from all sides, runs, rolls, fights, breaks and lifts things, talks, opens
// chests and doors, uses items. Everything goes through the pad, as with a person; nothing in the game is told to happen.
//
//   follow 180 60 0 [40 [2]]   the camera goes along with Link: distance, height, degrees around him (0: his face, 90: his
//                          left), and how high the point lies that it looks at. "follow off"
//   play name 900 [3]      so many steps in the place where he is; pictures are called name_what. With a number: not every
//                          show, only a face, a run, one other and the item of that number, then on to the things there
#ifndef WW_PORT_PLAYER_BOT_HPP
#define WW_PORT_PLAYER_BOT_HPP

struct PADStatus;

namespace bot {

void follow(float distance, float height, float degrees, float look, float turn = 0); // turn: degrees it goes on in a step
void followOff();
bool view(float* eye, float* center);    // Once per picture's step; false: the game's own camera

void play(const char* name, unsigned steps, int only = -1);
bool playing();
void step();                             // Once per step of the game
void press(PADStatus* pad);

} // namespace bot

#endif // WW_PORT_PLAYER_BOT_HPP
