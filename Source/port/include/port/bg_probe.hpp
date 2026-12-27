// See bg_probe.cpp. False if an answer of the game's collision differs from the original's.
#ifndef WW_PORT_BG_PROBE_HPP
#define WW_PORT_BG_PROBE_HPP

namespace bg_probe {
bool run(unsigned questions);
void auditGround(bool on);
unsigned groundResults(unsigned& different);
}

#endif // WW_PORT_BG_PROBE_HPP
