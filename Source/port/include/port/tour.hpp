// The automatic test: goes from room to room, measures each and writes the numbers down.
//
// Results: tour/<number>/summary.csv, a picture of every room and the log. Which room comes next is kept in
// tour/state.txt, so that a crash or an empty battery only costs that one room.
#ifndef WW_PORT_TOUR_HPP
#define WW_PORT_TOUR_HPP

#include <cstddef>

namespace tour {

struct Stage { const char *name, *label; unsigned short first, rooms; bool main; };
struct Room { signed char room; short point; };
extern const Stage kStages[];
extern const Room kRooms[];
extern const unsigned kStageCount, kRoomCount;
const char* label(const char* stage, int room);  // In words; the islands of the sea have their own names

enum Mode { Everything, Main, Stages, Rooms, Random, kModes };
unsigned count(Mode mode);
Mode modeOf(const char* name);               // kModes when there is none of this name

struct State {
    bool running;
    Mode mode;
    unsigned at, count, failures;            // The one being visited, how many there are, those that did not work
    const char *stage, *label, *folder;
    int room;
    double seconds;                          // Since the start of the test
};
State state();

// All from the game's main thread, between two steps.
bool start(Mode mode, bool goOn = false);
bool unfinished(Mode& mode, unsigned& at);   // A test that was broken off
void stop(const char* why);
bool next(char* plan, std::size_t size);     // The lines for the next room (port/harness.hpp); false at the end
void failed(const char* why);
struct Result { const char* name; unsigned steps; float game, game95, gameMost, paint, build, gpu, gpu95; unsigned late, lost, draws, triangles; };
void measured(const Result& result);

} // namespace tour

#endif // WW_PORT_TOUR_HPP
