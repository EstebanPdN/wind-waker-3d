#include "port/tour.hpp"

#include "port/host.hpp"
#include "port/log.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

#include "places.inc"

namespace tour {

#define S(name, label, first, rooms, main) {name, label, first, rooms, main},
#define R(room, point) {room, point},
#define I(name) name,
const Stage kStages[]{STAGES(S)};
const Room kRooms[]{ROOMS(R)};
const unsigned kStageCount = std::size(kStages), kRoomCount = std::size(kRooms);

namespace {

constexpr const char* kIslands[]{ISLANDS(I)};
constexpr unsigned kRandom = 40, kSteps = 150;
constexpr const char* kModeNames[]{"everything", "main", "stages", "rooms", "random"};

State gState;
std::string gFolder;                         // Of this test, below the port's own
unsigned short gOrder[std::size(kRooms)];
unsigned gSeed;
double gBegun;
bool gVisiting, gFailed;

const Stage& stageOf(unsigned room) {
    const Stage* s = kStages;
    while (room >= unsigned(s->first + s->rooms)) ++s;
    return *s;
}

unsigned order(Mode mode, unsigned seed) {
    unsigned n = 0;
    for (const Stage& s : kStages)
        if (mode == Main ? s.main : mode == Stages) gOrder[n++] = s.first;
    if (mode != Main && mode != Stages)
        for (; n < kRoomCount; ++n) gOrder[n] = u16(n);
    if (mode == Random) {
        for (unsigned i = 0; i < kRandom; ++i) {
            seed = seed * 1103515245 + 12345;
            std::swap(gOrder[i], gOrder[i + (seed >> 16) % (n - i)]);
        }
        n = kRandom;
    }
    return n;
}

std::string path(const char* name) { return os::folder() + ("/tour" + std::string(*name ? "/" : "")) + name; }

void remember(bool unfinished) {
    const std::string file = path("state.txt");
    if (!unfinished) {
        std::remove(file.c_str());
        return;
    }
    if (std::FILE* f = std::fopen(file.c_str(), "wb")) {
        std::fprintf(f, "%s %u %u %u %s\n", kModeNames[gState.mode], gState.at, gState.failures, gSeed, gFolder.c_str());
        std::fclose(f);
    }
}

struct Kept { Mode mode; unsigned at, failures, seed; char folder[16]; };
bool kept(Kept& k) {
    std::FILE* f = std::fopen(path("state.txt").c_str(), "rb");
    if (!f) return false;
    char name[16]{};
    const bool read = std::fscanf(f, "%15s %u %u %u %15s", name, &k.at, &k.failures, &k.seed, k.folder) == 5;
    std::fclose(f);
    for (unsigned i = 0; i < kModes; ++i)
        if (read && !std::strcmp(name, kModeNames[i])) return k.mode = Mode(i), true;
    return false;
}

void row(const char* format, ...) __attribute__((format(printf, 1, 2)));
void row(const char* format, ...) {
    std::FILE* f = std::fopen(path((gFolder + "/summary.csv").c_str()).c_str(), "ab");
    if (!f) return;
    va_list args;
    va_start(args, format);
    std::vfprintf(f, format, args);
    va_end(args);
    std::fclose(f);
}

} // namespace

const char* label(const char* stage, int room) {
    if (!std::strcmp(stage, "sea") && room >= 1 && room <= int(std::size(kIslands))) return kIslands[room - 1];
    for (const Stage& s : kStages)
        if (!std::strcmp(s.name, stage)) return s.label;
    return "";
}

unsigned count(Mode mode) {
    if (mode == Random) return kRandom;
    if (mode == Stages) return kStageCount;
    if (mode == Main) return unsigned(std::count_if(kStages, kStages + kStageCount, [](const Stage& s) { return s.main; }));
    return kRoomCount;
}

Mode modeOf(const char* name) {
    unsigned i = 0;
    while (i < kModes && std::strcmp(name, kModeNames[i])) ++i;
    return Mode(i);
}

State state() {
    if (gState.running) gState.seconds = (os::milliseconds() - gBegun) / 1000;
    return gState;
}

bool unfinished(Mode& mode, unsigned& at) {
    Kept k;
    if (!kept(k)) return false;
    mode = k.mode, at = k.at;
    return true;
}

bool start(Mode mode, bool goOn) {
    if (gState.running || mode >= kModes) return false;
    gState = {};
    gState.mode = mode;
    gBegun = os::milliseconds();
    os::makeFolder(path("").c_str());
    Kept k;
    if (goOn && kept(k)) {
        // The room it stopped in is counted as not working.
        gState.mode = k.mode, gState.at = k.at, gState.failures = k.failures + 1, gSeed = k.seed, gFolder = k.folder;
    } else {
        goOn = false;
        gSeed = unsigned(os::milliseconds() * 1000);
        char name[16];
        for (unsigned n = 1; n < 1000; ++n) {
            std::snprintf(name, sizeof name, "%03u", n);
            if (os::makeFolder(path(name).c_str())) break;
        }
        gFolder = name;
    }
    gState.count = order(gState.mode, gSeed);
    gState.folder = gFolder.c_str();
    gState.running = true;
    gVisiting = false;
    if (goOn) {
        const unsigned room = gOrder[std::min(gState.at, gState.count - 1)];
        row("%u,%s,%d,interrupted\n", gState.at + 1, stageOf(room).name, kRooms[room].room);
        ++gState.at;
    } else
        row("number,stage,room,label,steps,game,game 95%%,game most,paint,build,gpu,gpu 95%%,late,lost,draws,triangles\n");
    port::log("tour %s: %s, %u rooms, seed %u, from %u\n", gState.folder, kModeNames[gState.mode], gState.count, gSeed, gState.at + 1);
    return true;
}

void stop(const char* why) {
    if (!gState.running) return;
    state();
    port::log("tour %s: %s after %u of %u rooms, %u not working\n", gState.folder, why, gState.at, gState.count, gState.failures);
    gState.running = false;
    remember(false);
}

bool next(char* plan, std::size_t size) {
    if (!gState.running) return false;
    if (gVisiting) ++gState.at, gVisiting = false;
    if (gState.at >= gState.count) {
        stop("finished");
        return false;
    }
    remember(true);
    const unsigned room = gOrder[gState.at];
    const Stage& s = stageOf(room);
    gState.stage = s.name, gState.room = kRooms[room].room, gState.label = label(s.name, gState.room);
    std::snprintf(plan, size, "stage %s %d %d\nwait 30\nmeasure %s_%d %u\nshot /tour/%s/%03u_%s_%d\n", s.name, gState.room, kRooms[room].point, s.name, gState.room, kSteps, gState.folder, gState.at + 1, s.name, gState.room);
    gVisiting = true, gFailed = false;
    return true;
}

void failed(const char* why) {
    if (!gVisiting || gFailed) return;
    gFailed = true, ++gState.failures;
    row("%u,%s,%d,%s\n", gState.at + 1, gState.stage, gState.room, why);
}

void measured(const Result& r) {
    if (gVisiting) row("%u,%s,%d,\"%s\",%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u,%u,%u\n", gState.at + 1, gState.stage, gState.room, gState.label, r.steps, double(r.game), double(r.game95), double(r.gameMost), double(r.paint), double(r.build), double(r.gpu), double(r.gpu95), r.late, r.lost, r.draws, r.triangles);
}

} // namespace tour
