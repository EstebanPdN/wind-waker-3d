/*
 * pc_harness.h - what the game tells the 3DS platform layer while it runs.
 *
 * On the desktop these calls drive a test harness. Here they feed the port's boot log and its automatic
 * tests (Source/port/src/harness.cpp): each boot step is written once to the session log, so a console that
 * stops early shows how far it came. None of them changes the game.
 */
#ifndef PC_HARNESS_H
#define PC_HARNESS_H

#ifdef __cplusplus
extern "C" {
#endif

struct OSThread;
/* The OSThread record of the process's main thread, which runs main01. Usable in static initialisers. */
struct OSThread* pc_main_thread(void);

/* The game's main(): the console, its heaps and the disc are already up, so the first call only starts the log.
   The second fills the game's embedded data arrays from the disc and starts the SDK layer. */
void pc_harness_init(int argc, char* argv[]);
void pc_aurora_init(int argc, char* argv[]);

/* Around each turn of the game loop (main01): system events and the start of a picture, then its end. */
void pc_frame_begin(void);
void pc_frame_end(void);

/* Boot steps, in the order the game reaches them. */
void pc_heaps_created(void);
void pc_copydate_loaded(int status, const char* copydate);
void pc_opening_scene_called(void);
void pc_stage_created(const char* stageName, int roomNo, int stageFiles, int hasDzs);
void pc_title_drawn(void);
void pc_name_scene_drawn(int mainProc, int memCardCheckProc, int drawProc);
void pc_play_stage_started(const char* stage, int room, int point, int layer);
/* Writes "milestone <name>" once to the session log. */
void pc_milestone(const char* name);

/* dScnPly_Draw, after the actors' draws. */
static inline void pc_play_draw(void) {
}

/* A fixed test camera: with one set, eye and centre are replaced and 1 is returned. */
int pc_camera_override(float* eye, float* center);

/* Around JUTGamePad::read in mDoCPd_Read: scripted input for the automatic tests. */
void pc_pad_feed(void);
void pc_pad_read_done(void);

/* Game frames finished since the start. */
unsigned int pc_frame_count(void);

/* What the game's process manager is doing: the log of a crash or of a game that stands still names the process.
   Returns what was going on before, to be given back afterwards. */
enum { PC_DOING_CREATE = 1, PC_DOING_EXECUTE, PC_DOING_DRAW, PC_DOING_DELETE };
int pc_doing_watched(int what, int profile);
void pc_done_watched(int before);
extern int pc_doing_now;                /* What << 16 | profile */
extern int pc_doing_watch;              /* Somebody times them or wants them in the log */
static inline int pc_doing(int what, int profile) {
    const int before = pc_doing_now;
    if (pc_doing_watch) return pc_doing_watched(what, profile);
    pc_doing_now = what << 16 | profile;
    return before;
}
static inline void pc_done(int before) {
    if (pc_doing_watch) pc_done_watched(before);
    else pc_doing_now = before;
}
/* The same for the painter, which works for all of them: the part of the picture it is at. */
const char* pc_painting(const char* part);

/* Phases of one frame, measured by the port's profiler. */
enum {
    PC_PERF_CPD_READ = 0,    /* mDoCPd_Read */
    PC_PERF_AUD_EXECUTE = 1, /* mDoAud_Execute */
    PC_PERF_GAME = 2,        /* fapGm_Execute, the painter included */
    PC_PERF_PAINTER = 3,     /* mDoGph_Painter */
    PC_PERF_PAINTER2 = 4,
    PC_PERF_SPLIT = 5,
    PC_PERF_AFTER_DRAW = 6,  /* mDoGph_AfterOfDraw */
    PC_PERF_PHASES = 7,
};
void pc_perf_begin(int phase);
void pc_perf_end(int phase);

/* One NTSC retrace (59.94 Hz): 1001/60000 s. */
#define PC_RETRACE_PERIOD_NS 16683333ull

static inline void pc_trace_scene(int procName) {
    (void)procName;
}
static inline void pc_trace_resource(const char* path, int entryNum) {
    (void)path;
    (void)entryNum;
}

/* A rumble pattern of length 0 (or over 32 bits) reached a guard. The guards themselves stay in the game. */
enum {
    PC_VIB_GUARD_ROLLSHIFT = 0,
    PC_VIB_GUARD_MAKEBITS = 1,
    PC_VIB_GUARD_RUMBLE = 2,
    PC_VIB_GUARD_COUNT = 3,
};
static inline void pc_vibration_guard(int site) {
    (void)site;
}

/* OSPanic (JUT_ASSERT ends there too): writes the failure to the session log and stops. */
__attribute__((noreturn)) void pc_panic(const char* file, int line);

#ifdef __cplusplus
}
#endif

#endif /* PC_HARNESS_H */
