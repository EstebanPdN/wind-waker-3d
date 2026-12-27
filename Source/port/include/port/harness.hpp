// Automatic test runs, and the numbers of a running game.
//
// A plan is a text file; its lines are done one after the other while the game runs. On the emulator and on the
// console it lies on the SD card (Source/platforms/3ds/main.cpp), without one the game simply starts.
//
//   stage sea 44 206 [layer]   the first one, before any "until": start in this place instead of the title; later
//                              ones: go there
//   preset sailing             the boat, its sail, the baton (before the first stage line, like the next three)
//   event 2A80                 an event of the story has happened (hexadecimal)
//   item 20                    an item, as a chest gives it (hexadecimal)
//   time 22.5                  the hour of the day
//   until title                waits for: heaps opening stage play title name player movie title-return
//   wait 120                   steps of the game
//   press A+UP 5 [x y [cx cy]] holds buttons and sticks (-1 to 1) for so many steps; "none" for the sticks alone
//   hold none 120 0 1          like press, but starts the next command (e.g. measure) in the same step
//   camera ex ey ez cx cy cz   a fixed camera; "camera off"
//   follow 180 60 0 [40]       a camera that goes along with Link (port/player_bot.hpp)
//   play name 900              the automatic player: runs, fights, breaks and lifts things, talks, uses items
//   equip X 2D                 an item on a button (hexadecimal)
//   shape original             the 4:3 picture of the original; "shape wide": the whole screen
//   lists 2                    save the GPU's lists of the next two pictures
//   audit                      compare stalled lists to an independent copy made before submission
//   costs 2                    what each drawing of the next two pictures costs the GPU, into the log
//   probe 1000                 compares the game's collision with the original's way, for so many random questions
//   training                   writes what a build with WW_TRAIN has counted
//   video off                  no VRAM cache; "video images", "video meshes" or "video on" for both
//   video paced                both caches, at most three uploads per picture
//   levels two                 two levels of every image are mixed for each pixel; "levels one"
//   hd on                      the HD mode of the New 3DS; "hd off"
//   mist direct                draw dense mist at screen size for comparison; "mist layer" restores the default
//   record 20                  keeps the next seconds of sound (one recording at a time)
//   sound name                 waits for them and writes them to a file
//   tap 160 20                 tap the lower screen in native pixels
//   bottom name                capture the lower LCD after the last tap has been displayed
//   rooms name                 log resident background rooms without moving the player
//   shot name                  the upper screen goes to a file
//   lastshot name              finish all queued pictures before capturing, outside timed intervals
//   pair name                  three LCD pictures, with display numbers on packed New 3DS tests
//   dialog 480                 advance an active event, stop after at most this many steps
//   groundaudit on             verify repeated room queries against traversal until "groundaudit off"
//   measure name 300           averages over so many steps go to the log
//   timings on                 time individual actor calls during measures; "timings off" for final runs
//   trace                      the first creation, step and drawing of every kind of process go to the log at once,
//                              and everything in the first 40 steps of a stage
//   tour main                  the rest of the run is a tour of the rooms (port/tour.hpp): everything main stages rooms random
//   note text
//   end                        ends the program (so does the end of the plan)
#ifndef WW_PORT_HARNESS_HPP
#define WW_PORT_HARNESS_HPP

#include <cstddef>

namespace harness {

void movieFrame(unsigned frame, unsigned total);
void start(const char* plan);        // Null: no test. The text is copied

struct Numbers {                     // Of the last 30 steps, in milliseconds
    float game, paint, build, gpu;   // The whole step on the first core; its painting; a picture on the third; the GPU
    float mostGame;
    unsigned step, late, lost, draws, triangles;
    float pictures, speed;           // New pictures a second; the game's pace, 1 as it should be
    float stepLength;                // How long a step may take
    const char* stage;
    int room, layer;
    float place[3];                  // Where the player is
    unsigned heaps[5];               // Free, in KB: system, zelda, game, archive, resident
};
Numbers numbers();
unsigned steps();                    // Done since the start
bool go(const char* stage, int room, int point, int layer = -1); // False: not from here (a menu, a change of place)
unsigned doingNumber();              // What << 16 | the number of the profile
void doing(char* text, std::size_t size); // What the process manager is doing, in words

} // namespace harness

namespace hooks { void start(); }    // hooks.cpp: before the first thread of the game

#endif // WW_PORT_HARNESS_HPP
