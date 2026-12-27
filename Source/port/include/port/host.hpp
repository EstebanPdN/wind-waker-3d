// What the console services of the game (threads, time, disc, controllers) offer to the port itself.
#ifndef WW_PORT_HOST_HPP
#define WW_PORT_HOST_HPP

#include <cstddef>
#include <cstdint>

struct OSThread;
struct PADStatus;

namespace os {

// The calling thread becomes the game's main thread. First call of all.
void startThreads();
bool old3ds();

// Something every thread of the game carries along: `capture` runs in the thread that starts another one, `apply` in
// the new thread before its function. The game's current heap travels this way.
using Capture = void* (*)();
using Apply = void (*)(void*);
void carry(Capture capture, Apply apply);

// The next thread the game makes runs on this core instead of the game's own (0).
void nextThreadOn(int core);

// Name and state of every thread of the game, for the log of a program that no longer answers.
void describeThreads(void (*line)(const char*));

// The memory the game's heaps are made of (it is read by the graphics chip too) and what stands for the GameCube's sound
// memory. Also starts the clock.
bool startMemory(std::size_t arena, std::size_t aram);
bool startAram(std::size_t size);
void reportSound(const char* name);          // The sound chip's load since the last time, into the log
unsigned char* aram(std::uint32_t address);

// Opens the game's data on the SD card. Null, or what is wrong with it, in words for the owner of the console.
const char* openData(const char* path);
struct DiscNumbers { std::uint64_t bytes; unsigned reads; double milliseconds; }; // Read since the start
DiscNumbers discNumbers();
void logReads(bool on);                 // Each read goes to the log
bool saveSound(const char* name);        // What recordSound kept, as <name>.wav

// Where the memory card's file lies. The opening test uses "" for a fresh RAM-only card.
void saveTo(const char* path);

// Test runs press the buttons themselves; the lower screen's menu keeps them from the game.
using PadScript = void (*)(PADStatus*);
void padScript(PadScript script);
void blockPad(bool blocked);
void touchCamera(int x, int y);   // Drag on the local map on Old 3DS

// Keeps so many seconds of what the speakers get; true once they are complete, or when none is kept.
void recordSound(unsigned seconds);
bool soundRecorded();

// Starts the program again; it finds these bytes and gives them to restored(). The first is in main.cpp.
[[noreturn]] void restart(const void* bytes, std::size_t size);
void restored(const void* bytes, std::size_t size);

// Time since the program started, in milliseconds.
double milliseconds();

// Where the calling thread's time goes from here to there, as profile-<name>.txt. Does nothing in ordinary builds.
// Cache misses and the like of a WW_COUNTERS build; what has been counted since the last call belongs to `who`.
void countStart();
void countStep();
void counted(const char* what, const char* who);
void countEnd(const char* name, unsigned steps);
void profileStart();
void profileSound();                 // At each message of the sound thread: the profile may be of that one
void profileEnd(const char* name);

// ---- In main.cpp ----

void turn();                             // Between two steps of the game: the HOME button, the buttons
void finishLcd();                        // Publish this picture's fades after all upper-screen draws.
const char* folder();                    // The port's own folder on the SD card
bool makeFolder(const char* path);       // False: it was there already
bool tap(int x, int y);                  // Test plans, in lower LCD coordinates
bool saveBottom(const char* name);       // The lower screen, 320 x 240
bool savePicture(const char* name);      // The upper screen, as <name>.bmp in the folder of the test's results; "/name": in folder()
bool saveTraining();                 // Only in a build that counts; see system/training.cpp
void flushAll();                         // Everything the processor has not written to the memory yet
void keepLists(unsigned pictures);       // The GPU's lists of the next pictures as files, for Tools/checks/read_list.py
bool saveFile(const char* name, const void* head, std::size_t headSize, const void* bytes, std::size_t size); // There too
[[noreturn]] void endTest(bool passed, const char* detail);
[[noreturn]] void stop(const char* why); // Something the game cannot go on from: the log, a screen that says so, the end

} // namespace os

#endif // WW_PORT_HOST_HPP
