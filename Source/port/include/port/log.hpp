// The port's log: text kept in memory and written to the SD card by a thread that only runs when nothing else does.
// One write to the card takes tens of milliseconds, so nobody who logs waits for it.
#ifndef WW_PORT_LOG_HPP
#define WW_PORT_LOG_HPP

#include <cstddef>

namespace port {

bool startLog(const char* path);     // Keeps the last start's file as <path>.last
void stopLog();                      // Writes what is left and ends the thread
void flushLog();                     // Returns when everything so far is on the card
void log(const char* format, ...) __attribute__((format(printf, 1, 2)));
void logBytes(const char* text, std::size_t size);

// A crash of the calling thread writes its registers and the likely callers to the log and ends the program.
// `note` adds a line of its own to what is written.
void catchCrashes(void (*note)(char* text, std::size_t size) = nullptr);

} // namespace port

#endif // WW_PORT_LOG_HPP
