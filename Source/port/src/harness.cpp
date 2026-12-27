#include "port/harness.hpp"
#include "port/burst.hpp"
#include "port/lcd_effect.hpp"

#include "port/bg_probe.hpp"

#include "pc/game_hooks.h"
#include "pc/pc_harness.h"
#include "port/frame.hpp"
#include "port/hd.hpp"
#include "port/host.hpp"
#ifdef WW_3DS
namespace os { void testDump(); }
#endif
#include "port/log.hpp"
#include "port/mixer.hpp"
#include "port/picture.hpp"
#include "port/player_bot.hpp"
#include "port/settings.hpp"
#include "port/tour.hpp"
#include "render/render.hpp"
#include "render/audit.hpp"
#include "render/mist.hpp"

#include "d/dolzel.h"
#include "d/d_com_inf_game.h"
#include "d/d_item.h"
#include "d/actor/d_a_player.h"
#include "d/actor/d_a_player_main.h"
#include "d/d_kankyo.h"
#include "d/d_item_data.h"
#include "d/d_s_logo.h"
#include "f_op/f_op_overlap_mng.h"
#include "f_op/f_op_scene_mng.h"
#include "f_pc/f_pc_manager.h"
#include "f_pc/f_pc_name.h"
#include "m_Do/m_Do_audio.h"
#include "m_Do/m_Do_ext.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/JKernel/JKRExpHeap.h"
#include "JSystem/JParticle/JPAPen.h"
#include "dolphin/pad.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int pc_doing_now, pc_doing_watch;     // C names, see pc_harness.h

namespace harness {
namespace {

using port::log;

constexpr std::size_t kPlan = 16 * 1024;
char gPlan[kPlan];
const char* gAt;                     // The line that comes next
bool gTest, gTouring;

struct Stage { char name[16]; int room, point, layer; bool there; };
Stage gBoot;                         // The first stage line; everything before it belongs to it
Stage gNext;                         // Where to go as soon as the scene allows it
const char* gBootEnd;

// What the current line waits for.
unsigned gWait;                      // Steps
bool gBurstPending;
unsigned gDialogLeft;
char gUntil[16];
char gSound[32];                     // The name of the recording that is waited for
unsigned gPatience;
unsigned gPlayed;                    // The step at which the player was there
unsigned gSeen;                      // Milestones since the last stage line, one bit each
constexpr const char* kMilestones[]{"heaps", "opening", "stage", "play", "title", "name", "player", "movie", "title-return"};

struct Hold { unsigned steps; u16 buttons; float x, y, cx, cy; } gHold;
struct Camera { float eye[3], center[3]; bool on; } gCamera;

// ---- Numbers ----

struct Sample { float game, paint, build, gpu; };
constexpr unsigned kMost = 1800;
Sample gSamples[kMost];
unsigned gSampled, gSampleEnd;
unsigned gStepCount[2];              // Steps with one or two refreshes to finish
float gStepPeak[2];
char gSampleName[32];
struct MovieProgress {
    unsigned draws, first, last, skipped, total;
} gMovie;
unsigned gLateBefore, gLostBefore, gShownBefore;
unsigned gLastLate;
std::uint64_t gTickBefore;

double gStepStart, gPhaseStart[PC_PERF_PHASES];
float gPhase[PC_PERF_PHASES];
unsigned gSteps;
Numbers gNumbers;
float gSumGame, gSumPaint, gMostGame;
unsigned gSummed, gSummedShown, gSummedPictures;
std::uint64_t gSummedTick;
double gSummedFrom;

struct Spread { float mean, most95, most; };
Spread report(const char* what, float Sample::*value, unsigned count) {
    static float sorted[kMost];
    float sum = 0;
    for (unsigned i = 0; i < count; ++i) sum += sorted[i] = gSamples[i].*value;
    std::sort(sorted, sorted + count);
    const Spread s{sum / float(count), sorted[count * 95 / 100], sorted[count - 1]};
    log("  %-6s mean %6.2f  95%% %6.2f  most %6.2f ms\n", what, double(s.mean), double(s.most95), double(s.most));
    return s;
}

void heapLine(const char* name, JKRExpHeap* heap) {
    if (heap) log("  %-9s %6ld KB used, %6ld KB free, largest piece %6ld KB\n", name, long(heap->getHeapSize() - heap->getTotalFreeSize()) / 1024, long(heap->getTotalFreeSize()) / 1024, long(heap->getFreeSize()) / 1024);
}
void heaps() {
    heapLine("system", static_cast<JKRExpHeap*>(JKRHeap::getSystemHeap()));
    heapLine("zelda", mDoExt_getZeldaHeap());
    heapLine("game", mDoExt_getGameHeap());
    heapLine("archive", mDoExt_getArchiveHeap());
    heapLine("resident", mDoExt_getResidentHeap());
}

unsigned blocksBefore;
void reportActors();
void endMeasure() {
    const unsigned starved = mixer::missedBlocks() - blocksBefore;
    os::reportSound(gSampleName);
    reportActors();
    const render::Numbers n = render::numbers();
    os::profileEnd(gSampleName);
    os::logReads(false);
    if (gTickBefore && n.refreshTick > gTickBefore) {
        const unsigned shown = n.pictures - gShownBefore;
        const double seconds = double(n.refreshTick - gTickBefore) / 268111856.0;
        log("screen %s: %u new pictures in %.4f s, %.2f fps, %u repeats\n", gSampleName, shown, seconds, shown / seconds, n.late - gLateBefore);
    }
    log("measure %s: %u steps in %s; pictures late %u, things lost %u, draws %u, triangles %u\n", gSampleName, gSampled, dComIfGp_getStartStageName(), n.late - gLateBefore, n.lost - gLostBefore, n.draws, n.triangles);
    log("measure %s: in the GPU's memory %u images of %u KB, %u meshes of %u KB, %u KB free\n", gSampleName, n.images, n.imageBytes >> 10, n.meshes, n.meshBytes >> 10, n.freeBytes >> 10);
    log("logic %s: %u single peak %.4f ms, %u double peak %.4f ms\n",
        gSampleName, gStepCount[0], double(gStepPeak[0]), gStepCount[1], double(gStepPeak[1]));
    log("presented %s: %u timed, build peak %.4f ms, gpu peak %.4f ms\n",
        gSampleName, n.timedPictures, double(n.peakBuildMs), double(n.peakGpuMs));
    log("slowest %s: clear %.4f list %.4f copies %.4f transfer %.4f ms\n", gSampleName,
        double(n.peakClearMs), double(n.peakListMs), double(n.peakCopyMs), double(n.peakTransferMs));
    log("sound %s: %u blocks unavailable\n",gSampleName,starved);
    if (gMovie.draws)
        log("movie %s: %u draws, frames %u through %u of %u, skipped %u\n",
            gSampleName, gMovie.draws, gMovie.first, gMovie.last, gMovie.total, gMovie.skipped);
    if (n.crooked) log("measure %s: %u misaligned texture uses since launch\n", gSampleName, n.crooked);
    if (gSampled) {
        const Spread game = report("game", &Sample::game, gSampled), paint = report("paint", &Sample::paint, gSampled);
        const Spread build = report("build", &Sample::build, gSampled), gpu = report("gpu", &Sample::gpu, gSampled);
        tour::measured({gSampleName, gSampled, game.mean, game.most95, game.most, paint.mean, build.mean, gpu.mean, gpu.most95, n.late - gLateBefore, n.lost - gLostBefore, n.draws, n.triangles});
    }
    heaps();
    gSampleEnd = gSampled = 0;
}

// ---- What the process manager does ----

constexpr const char* kProcesses[]{
#include "process_names.inc"
};
static_assert(std::size(kProcesses) == fpcNm_MAX_NUM_e + 1 && fpcNm_GAMEOVER_e == fpcNm_MAX_NUM_e - 1);
constexpr const char* kDoing[]{"nothing", "create", "execute", "draw", "delete"};
int& gDoing = pc_doing_now;          // What << 16 | profile
const char* gPainting;               // The part of the picture the painter is at
bool gTrace;
bool gTimeActors;
unsigned gTimedDepth;
double gActorStart[16], gChildTime[16], gLongestTime;
int gLongestActor;
unsigned gTraceAll;                  // Everything goes to the log until this step
u8 gTraced[std::size(kProcesses)];

void doingText(int doing, char* text, std::size_t size) {
    if (gPainting) {
        std::snprintf(text, size, "paint %s", gPainting);
        return;
    }
    const unsigned profile = unsigned(doing) & 0xFFFF, what = unsigned(doing) >> 16;
    std::snprintf(text, size, "%s %s", kDoing[what < std::size(kDoing) ? what : 0], !what ? "" : profile < std::size(kProcesses) ? kProcesses[profile] : "?");
}

// Cost attribution is enabled only by a diagnostic plan. Track exclusive
// wall time and the number of calls without patching any return addresses.
struct ActorCost { float total; unsigned calls; };
ActorCost costsByAction[std::size(kDoing)][std::size(kProcesses)];
// pc_painting() is called once at the start of each scene pass. All labels
// are literals. Keep timing out of the ordinary survey and the render worker.
struct PaintCost { const char* name; double ms; JPAPen::Tally particles; };
PaintCost paintPhases[24];
double paintBegan;
// Whatever has been counted so far belongs to the part of the picture or the actor that ends or is interrupted here.
void countTo() {
    const unsigned profile = unsigned(gDoing) & 0xFFFF, what = unsigned(gDoing) >> 16;
    if (gPainting) os::counted("paint", gPainting);
    else os::counted(kDoing[what < std::size(kDoing) ? what : 0], what && profile < std::size(kProcesses) ? kProcesses[profile] : "");
}
void closePaintPhase(double now) {
    if (!gPainting) return;
    for (auto& part : paintPhases) {
        if (part.name && part.name != gPainting) continue;
        part.name = gPainting;
        part.ms += now - paintBegan;
        const auto& tally = JPAPen::sTally;
        part.particles.particles += tally.particles, part.particles.unseen += tally.unseen;
        part.particles.quads += tally.quads, part.particles.cells += tally.cells;
        break;
    }
    JPAPen::sTally = {};
}
void reportActors() {
    if (!gTimeActors || !gSampled) return;
    os::countEnd(gSampleName, gSampled);
    const auto worker=mixer::endTiming();
    const auto schedule=mixer::oldSchedule();
    if (worker.groups)
        log("audio %s: %.3f ms per step, %s %.3f mixing, %.2f groups\n",gSampleName,
            worker.workUs/(1000.0*gSampled),schedule==mixer::OldSchedule::Adaptive ? "shared" :
                schedule==mixer::OldSchedule::Worker ? "parallel" : "including",
            worker.mixUs/(1000.0*gSampled),double(worker.groups)/gSampled);
    if (schedule==mixer::OldSchedule::Adaptive)
        log("routing %s: %u of %u groups on core 1\n",gSampleName,worker.parallelGroups,worker.groups);
    for (const auto& part : paintPhases)
        if (part.name) log("paint %s: %s %.3f ms per step\n", gSampleName, part.name, part.ms / gSampled);
    for (const auto& part : paintPhases)
        if (part.name && (part.particles.particles || part.particles.quads))
            log("particles %s: %s %.1f per step, %.1f unseen, %.1f quads, %.1f bent cells\n", gSampleName, part.name,
                double(part.particles.particles) / gSampled, double(part.particles.unseen) / gSampled,
                double(part.particles.quads) / gSampled, double(part.particles.cells) / gSampled);
    for (unsigned rank = 0; rank < 16; ++rank) {
        unsigned kind = 0, which = 0;
        for (unsigned k = 1; k < std::size(kDoing); ++k)
            for (unsigned p = 0; p < std::size(kProcesses); ++p)
                if (costsByAction[k][p].total > costsByAction[kind][which].total) kind = k, which = p;
        if (!kind) break;
        auto& c = costsByAction[kind][which];
        log("actor %s: %s %s %.3f ms per step, %.2f calls\n", gSampleName, kDoing[kind], kProcesses[which],
            double(c.total) / gSampled, double(c.calls) / gSampled);
        c = {};
    }
}

// ---- The plan ----

u16 buttonsIn(const char* text) {
    static constexpr struct { const char* name; u16 bit; } kButtons[]{
        {"START", PAD_BUTTON_START}, {"LEFT", PAD_BUTTON_LEFT}, {"RIGHT", PAD_BUTTON_RIGHT}, {"DOWN", PAD_BUTTON_DOWN}, {"UP", PAD_BUTTON_UP},
        {"A", PAD_BUTTON_A}, {"B", PAD_BUTTON_B}, {"X", PAD_BUTTON_X}, {"Y", PAD_BUTTON_Y}, {"Z", PAD_TRIGGER_Z}, {"L", PAD_TRIGGER_L}, {"R", PAD_TRIGGER_R}};
    u16 bits = 0;
    while (*text) {
        const std::size_t n = std::strcspn(text, "+");
        for (const auto& b : kButtons)
            if (std::strlen(b.name) == n && !std::strncmp(b.name, text, n)) bits |= b.bit;
        text += n + (text[n] == '+');
    }
    return bits;
}

void press(PADStatus* s) {
    bot::press(s);
    if (!gHold.steps) return;
    const auto stick = [](float v) { return s8(std::clamp(v, -1.f, 1.f) * 100); };
    s->button |= gHold.buttons;
    if (gHold.x || gHold.y) s->stickX = stick(gHold.x), s->stickY = stick(gHold.y);
    if (gHold.cx || gHold.cy) s->substickX = stick(gHold.cx), s->substickY = stick(gHold.cy);
    if (gHold.buttons & PAD_TRIGGER_L) s->triggerLeft = 255;
    if (gHold.buttons & PAD_TRIGGER_R) s->triggerRight = 255;
}

int slotOf(u8 item) {
    for (int slot = 0; slot < dInvSlot_ItemLast_e; ++slot)
        if (dComIfGs_getItem(slot) == item) return slot;
    return -1;
}
void give(u8 item, int button = -1) {
    if (!dComIfGs_checkGetItem(item)) execItemGet(item);
    const int slot = button < 0 ? -1 : slotOf(item);
    if (slot >= 0) dComIfGs_setSelectItem(button, u8(slot));
}

// The state of the story as after the second pearl: the boat, its sail, the baton and the song of the wind; the whole
// sea is open but for the fortress. The list is SwitchWaker's.
void sailing() {
    for (u16 bit : {0x0F80, 0x2A08, 0x0908, 0x0902, 0x0A80, 0x1980, 0x0A20, 0x0A08, 0x2A80}) dComIfGs_onEventBit(bit);
    give(dItemNo_SAIL_e, dItemBtn_X_e);
    give(dItemNo_WIND_WAKER_e, dItemBtn_Y_e);
    give(dItemNo_WINDS_REQUIEM_e);
    give(dItemNo_TELESCOPE_e);
    give(dItemNo_PEARL_FARORE_e);
}

bool readStage(const char* rest, Stage& s) {
    s = {};
    s.layer = -1;
    s.there = std::sscanf(rest, "%15s %d %d %d", s.name, &s.room, &s.point, &s.layer) >= 3;
    if (!s.there) log("plan: a stage needs a name, a room and a point: %s\n", rest);
    return s.there;
}

bool seen(const char* name);

// One line; `boot`: before the first place of the game exists.
void run(const char* line, bool boot) {
    char word[16]{};
    int used = 0;
    if (std::sscanf(line, "%15s %n", word, &used) < 1 || word[0] == '#') return;
    const char* rest = line + used;
    const auto is = [&](const char* w) { return !std::strcmp(word, w); };
    if (is("preset")) { if (!std::strncmp(rest, "sailing", 7)) sailing(); }
    else if (is("event")) dComIfGs_onEventBit(u16(std::strtoul(rest, nullptr, 16)));
    else if (is("item")) give(u8(std::strtoul(rest, nullptr, 16)));
    else if (is("time")) dComIfGs_setTime(std::strtof(rest, nullptr) * 15);
    else if (is("shape")) picture::setShape(std::strncmp(rest, "original", 8) ? picture::Shape::Wide : picture::Shape::Original);
    else if (is("hdtry")) {
        render::gHdTry = unsigned(std::atoi(rest));
        if (render::gHdTry == 10) {
            const auto& e = g_env_light;
            log("hd gain %.3f fog %d %d %d from %.0f to %.0f light %.0f %.0f %.0f\n", double(render::gHdGain), e.mFogColor.r, e.mFogColor.g, e.mFogColor.b,
                double(e.mFogStartZ__setLight), double(e.mFogEndZ__setLight), double(e.mBaseLightInfluence.mPos.x), double(e.mBaseLightInfluence.mPos.y), double(e.mBaseLightInfluence.mPos.z));
            for (unsigned i = 0; i < render::gHdCount; ++i) {
                const native::Look& l = render::gHdLook[i];
                log("look %u channels %x %x material alpha %d\n", i, unsigned(render::gHdLooks[i].channel[0]), unsigned(render::gHdLooks[i].channel[1]), render::gHdLooks[i].colors.material[3]);
                log("look %u light %u flags %x units %d %d %d buffer %x low %d %d %d %d high %d %d %d %d select %d %d %d %d start %d alpha %x\n", i, render::gHdKind[i], l.flags, l.unit[0], l.unit[1], l.unit[2],
                    l.bufferUpdate, l.low[0], l.low[1], l.low[2], l.low[3], l.high[0], l.high[1], l.high[2], l.high[3], l.select[0], l.select[1], l.select[2], l.select[3], l.bufferColor[0], unsigned(render::gHdLooks[i].pixel.alphaTest));
                for (unsigned k = 0; k < l.stageCount; ++k)
                    log("  stage %u source %08x operand %08x combiner %08x scale %08x constant %d %d %d %d\n", k, unsigned(l.stage[k].source), unsigned(l.stage[k].operand),
                        unsigned(l.stage[k].combiner), unsigned(l.stage[k].scale), l.stage[k].constant[0], l.stage[k].constant[1], l.stage[k].constant[2], l.stage[k].constant[3]);
            }
            render::gHdCount = 0;
            for (unsigned i = 0; i < render::gHdMeshes; ++i) {
                const auto& m = render::gHdMesh[i];
                if (m.triangles > 20) log("mesh %s: %u triangles light %u blend %x alpha %x flags %x depth %x actor %d still %d unit2 %u\n", render::hdMaterial(*m.model, m.shape), m.triangles, m.noted, m.blend, m.alpha, m.flags, m.depth, m.actor, m.still, m.unit);
            }
            render::gHdMeshes = 0;
            unsigned* const e_ = render::gHdEdge;
            log("edges: not noted %u noted %u; in vertex %u off %u alpha %u raster %u no stage %u edged %u\n", e_[0], e_[1], e_[2], e_[3], e_[4], e_[5], e_[6], e_[7]);
            std::fill(e_, e_ + 8, 0u);
            unsigned* const s_ = render::gHdSun;
            log("sun: drawn %u, twice %u, scenery anew %u, far %u, kilopixels %u, triangles %u, draws %u\n", s_[0], s_[1], s_[2], s_[3], s_[4], s_[5], s_[6]);
            std::fill(s_, s_ + 8, 0u);
        }
    }
    else if (is("hd")) settings::now.hd = std::strncmp(rest, "on", 2) == 0;
    else if (is("mist")) render::directMist(std::strcmp(rest, "direct") == 0);
    else if (is("audit")) {
        if (!render::auditLists()) os::endTest(false, "no memory for list audit");
        log("GPU command audit on\n");
    }
    else if (is("video") && !std::strcmp(rest, "paced")) {
        render::paceVideoUploads();
        log("Video uploads limited to three per picture\n");
    }
    else if (is("video")) {
        const bool on = std::strcmp(rest, "off") != 0;
        render::useVideoMemory(on && std::strcmp(rest, "meshes"), on && std::strcmp(rest, "images"));
    }
    else if (is("groundaudit")) {
        const bool on = std::strcmp(rest, "on") == 0;
        if (!on) {
            unsigned different;
            const unsigned replayed = bg_probe::groundResults(different);
            log("ground audit: %u repeated queries, %u mismatches\n", replayed, different);
            if (!replayed || different) os::endTest(false, "ground cache verification failed");
        } else log("Ground cache audit on\n");
        bg_probe::auditGround(on);
    }
    else if (boot) return;
    else if (is("stage")) {
        if (readStage(rest, gNext)) {
            log("plan: to %s, room %d, point %d\n", gNext.name, gNext.room, gNext.point);
            gSeen = 0;
            std::strcpy(gUntil, "play");
            gPatience = 1800;
        }
    }
    else if (is("until")) {
        std::sscanf(rest, "%15s", gUntil);
        gPatience = !std::strcmp(gUntil, "movie") || !std::strcmp(gUntil, "title-return") ? 18000 : 3600;
    }
    else if (is("wait")) gWait = unsigned(std::atoi(rest));
    else if (is("dialog")) {
        gDialogLeft = unsigned(std::atoi(rest));
        gWait = 1;
    }
    else if (is("press") || is("hold")) {
        char names[64]{};
        gHold = {};
        std::sscanf(rest, "%63s %u %f %f %f %f", names, &gHold.steps, &gHold.x, &gHold.y, &gHold.cx, &gHold.cy);
        gHold.buttons = buttonsIn(names);
        if (is("press")) gWait = gHold.steps + 1;
    }
    else if (is("camera")) {
        float v[6];
        gCamera.on = std::sscanf(rest, "%f %f %f %f %f %f", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6;
        if (gCamera.on) std::copy(v, v + 3, gCamera.eye), std::copy(v + 3, v + 6, gCamera.center);
    }
    else if (is("follow")) {
        float v[5]{180, 60, 0, 45, 0}; // The last: how many degrees it goes on in a step
        if (std::sscanf(rest, "%f %f %f %f %f", v, v + 1, v + 2, v + 3, v + 4) >= 3) bot::follow(v[0], v[1], v[2], v[3], v[4]);
        else bot::followOff();
    }
    else if (is("move")) {           // The player, by so much
        float v[3];
        fopAc_ac_c* const player = dComIfGp_getPlayer(0);
        if (std::sscanf(rest, "%f %f %f", v, v + 1, v + 2) == 3 && player) {
            const cXyz to = player->current.pos + cXyz(v[0], v[1], v[2]);
            // execute() puts the player back to where it left it, if only the position changes.
            if (fopAcM_GetName(player) == fpcNm_PLAYER_e) static_cast<daPy_lk_c*>(player)->debugPlace(to, player->shape_angle.y);
            log("the player is at %.0f %.0f %.0f\n", player->current.pos.x, player->current.pos.y, player->current.pos.z);
        }
    }
    else if (is("play")) {
        char name[24]{};
        unsigned steps = 0;
        if (int only = -1; std::sscanf(rest, "%23s %u %d", name, &steps, &only) >= 2) bot::play(name, steps, only);
    }
    else if (is("equip")) {
        char button = 0;
        unsigned item = 0;
        if (std::sscanf(rest, "%c %x", &button, &item) == 2 && button >= 'X' && button <= 'Z') give(u8(item), button - 'X' + dItemBtn_X_e);
    }
    else if (is("flush")) os::flushAll();
    else if (is("lists")) os::keepLists(unsigned(std::atoi(rest)));
    else if (is("costs")) render::costs([](const char* line) { log("%s", line); }, unsigned(std::atoi(rest)));
    else if (is("probe")) {
        if (!bg_probe::run(unsigned(std::atoi(rest)))) os::endTest(false, "collision probe mismatch");
    }
    else if (is("training")) os::saveTraining();
    else if (is("levels")) render::blendLevels(std::strncmp(rest, "two", 3) == 0);
    else if (is("record")) os::recordSound(unsigned(std::atoi(rest)));
    else if (is("sound")) std::sscanf(rest, "%31s", gSound);
    else if (is("tap")) {
        int x, y;
        if (std::sscanf(rest, "%d %d", &x, &y) != 2 || !os::tap(x, y)) os::endTest(false, "invalid panel tap");
        log("tap %d %d at step %u\n", x, y, gSteps);
        gWait = 1;
    }
    else if (is("rooms")) {
        // Read the stage's own status after the capture and outside timing.
        // A registered background is not a visit by the player.
        for (int room=0;room<64;++room) {
            if (!dComIfGp_roomControl_checkStatusFlag(room,0x01) ||
                 dComIfGp_roomControl_checkStatusFlag(room,0x04)) continue;
            log("resident %s: %s room %d displayed %d\n",rest,dComIfGp_getStartStageName(),
                room,!!dComIfGp_roomControl_checkRoomDisp(room));
        }
    }
#ifdef WW_3DS
    else if (is("dump-chord")) os::testDump();
#endif
    else if (is("bottom")) {
        char name[48]{};
        if (std::sscanf(rest, "%47[a-zA-Z0-9_-]", name) != 1 || !os::saveBottom(name)) os::endTest(false, "lower screen capture failed");
        log("bottom %s at step %u: saved\n", name, gSteps);
    }
    else if (is("shot") || is("lastshot")) {
        // A slow control run may have more pending pictures. Drain both
        // the builder and the LCD queue outside the measurement window.
        if (is("lastshot")) {
            render::finish();
            render::waitRefresh(render::refreshes() + 5);
        }
        char name[48]{};
        std::sscanf(rest, "%47s", name);
        if (seen("player")) {
            auto* player = dComIfGp_getPlayer(0);
            if (player && fopAcM_GetName(player) == fpcNm_PLAYER_e && !fpcM_IsCreating(fopAcM_GetID(player))) {
                const auto& sky = g_env_light.mVrSkyColor;
                log("event active %s: %d\n", name, int(dComIfGp_event_runCheck()));
                log("position %s: hd %d xyz %.1f %.1f %.1f\n", name, int(hd::on()),
                    player->current.pos.x, player->current.pos.y, player->current.pos.z);
                const bool casual = daPy_getPlayerActorClass()->checkNoResetFlg1(daPy_py_c::daPyFlg1_CASUAL_CLOTHES);
                log("visual %s: clothes %s sword %02x shield %02x boat %d hour %d night %d rain %d hidden %d sky %d %d %d\n",
                    name, casual ? "casual" : "hero", int(dComIfGs_getSelectEquip(0)), int(dComIfGs_getSelectEquip(1)),
                    !!dComIfGp_checkPlayerStatus0(0, daPyStts0_SHIP_RIDE_e), dKy_getdaytime_hour(),
                    !!dKy_checkEventNightStop(), g_env_light.mRainCount, int(g_env_light.mbVrboxInvisible),
                    int(sky.r), int(sky.g), int(sky.b));
                for (const LIGHT_INFLUENCE* l : g_env_light.mpPLights)
                    if (l && l->mPower > 1) log("  light %.0f %.0f %.0f power %.0f colour %d %d %d\n", l->mPos.x, l->mPos.y, l->mPos.z,
                                                l->mPower, int(l->mColor.r), int(l->mColor.g), int(l->mColor.b));
            }
            log("capture %s: stage %s room %d player %d\n", name, dComIfGp_getStartStageName(),
                int(dComIfGp_roomControl_getStayNo()), player ? int(fopAcM_GetRoomNo(player)) : -1);
        }
        log("shot %s at step %u, %u since the player came: %s\n", name, gSteps, gSteps - gPlayed, os::savePicture(name) ? "saved" : "not saved");
    }
    else if (is("pair")) {           // Three refreshes in a row: the picture between two steps is among them
        if (os::beginBurst(rest)) {
            gBurstPending = true;
            gWait = 9;              // Keep producing frames while the reader follows the LCD.
            return;
        }
        if (!os::old3ds()) os::endTest(false, "could not start screen burst");
        const unsigned from = render::refreshes();
        for (unsigned k = 0; k < 3; ++k) {
            char name[48];
            std::snprintf(name, sizeof name, "%.40s_%c", rest, 'a' + char(k));
            render::waitRefresh(from + 1 + k);
            if (!os::savePicture(name)) log("%s not saved\n", name);
        }
    }
    else if (is("measure")) {
        gSampled = 0;
        blocksBefore = mixer::missedBlocks();
        if (gTimeActors) {
            std::memset(costsByAction, 0, sizeof costsByAction);
            for (auto& part : paintPhases) part = {};
            JPAPen::sTally = {};     // Counted since the last measurement
            mixer::beginTiming();
        }
        gMovie = {};
        gStepCount[0] = gStepCount[1] = 0;
        gStepPeak[0] = gStepPeak[1] = 0;
        gSampleEnd = 0;
        std::sscanf(rest, "%31s %u", gSampleName, &gSampleEnd);
        gSampleEnd = std::min(gSampleEnd, kMost);
        const render::Numbers n = render::numbers(true);
        gLateBefore = n.late, gLostBefore = n.lost;
        gLastLate = n.late;
        gShownBefore = n.pictures, gTickBefore = n.refreshTick;
        if (gTimeActors) os::countStart();
        os::profileStart();
        os::logReads(true);
    }
    else if (is("timings")) gTimeActors = std::strcmp(rest, "off") != 0, pc_doing_watch = gTimeActors || gTrace;
    else if (is("trace")) gTrace = true, pc_doing_watch = 1;
    else if (is("tour")) {
        char name[16]{};
        std::sscanf(rest, "%15s", name);
        if (!tour::start(tour::modeOf(name))) log("plan: no tour %s\n", name);
    }
    else if (is("note")) log("note: %s\n", rest);
    else if (is("end")) os::endTest(true, "plan done");
    else log("plan: what is \"%s\"?\n", word);
}

bool nextLine(const char*& at, char (&line)[128]) {
    if (!at || !*at) return false;
    const std::size_t n = std::strcspn(at, "\r\n"), kept = std::min(n, sizeof line - 1);
    std::memcpy(line, at, kept);
    line[kept] = 0;
    at += n;
    at += std::strspn(at, "\r\n");
    return true;
}

bool seen(const char* name) {
    for (unsigned i = 0; i < std::size(kMilestones); ++i)
        if (!std::strcmp(kMilestones[i], name)) return gSeen >> i & 1;
    return true;
}
void reached(const char* name) {
    for (unsigned i = 0; i < std::size(kMilestones); ++i)
        if (!std::strcmp(kMilestones[i], name)) gSeen |= 1u << i;
}

// The first step in which the scene runs and has its player: what the reference's harness counts from as well.
void lookForPlayer() {
    if (!seen("play") || seen("player")) return;
    const auto there = [](const base_process_class* p) { return p && !fpcM_IsCreating(p->mBsPcId); };
    fopAc_ac_c* player = dComIfGp_getPlayer(0);
    if (!there(fpcM_SearchByName(fpcNm_PLAY_SCENE_e)) || !player || fopAcM_GetName(player) != fpcNm_PLAYER_e || fpcM_IsCreating(fopAcM_GetID(player))) return;
    pc_milestone("the player is there");
    gPlayed = gSteps;
    reached("player");
}

void turn() {
    lookForPlayer();
    if (gHold.steps) --gHold.steps;
    bot::step();
    if (bot::playing()) return;
    const bool touring = tour::state().running;
    if (gTouring != touring) gAt = nullptr, gUntil[0] = gSound[0] = 0, gWait = gSampleEnd = 0, gTouring = touring;
    if ((!gTest && !touring) || gSampleEnd) return;
    if (gNext.there && go(gNext.name, gNext.room, gNext.point, gNext.layer)) gNext.there = false, gSeen = 0;
    if (gUntil[0]) {
        if (gNext.there || !seen(gUntil)) {
            if (--gPatience) return;
            char detail[64];
            std::snprintf(detail, sizeof detail, "waited too long for %s", gUntil);
            log("plan: %s\n", detail);
            if (!touring) os::endTest(false, detail);
            tour::failed(detail);
            gNext.there = false;
            gAt = nullptr;
        }
        gUntil[0] = 0;
    }
    if (gSound[0]) {
        if (!os::soundRecorded()) return;
        log("sound %s: %s\n", gSound, os::saveSound(gSound) ? "saved" : "not saved");
        gSound[0] = 0;
    }
    if (gWait && --gWait) return;
    if (gDialogLeft) {
        if (dComIfGp_event_runCheck()) {
            if (--gDialogLeft == 0) os::endTest(false, "dialog did not finish");
            if (gDialogLeft % 12 == 0) gHold = {2, PAD_BUTTON_A, 0, 0, 0, 0};
            return;
        }
        gDialogLeft = 0;
        gHold = {};
    }
    if (gBurstPending) {
        if (!os::finishBurst()) os::endTest(false, "incomplete screen burst");
        gBurstPending = false;
    }
    char line[128];
    while (!gWait && !gUntil[0] && !gSampleEnd && !gSound[0] && !bot::playing()) {
        if (!nextLine(gAt, line)) {
            if (touring) {
                if (!tour::next(gPlan, sizeof gPlan)) {
                    if (gTest) os::endTest(!tour::state().failures, "tour done"); // The plan ended with it
                    return;
                }
                gAt = gPlan;
                continue;
            }
            os::endTest(true, "plan done");
        }
        run(line, false);
        if (tour::state().running && !touring) return; // It begins with the next step
    }
}

} // namespace

void start(const char* plan) {
    gTest = plan != nullptr;
    if (!gTest) return;
    std::strncpy(gPlan, plan, kPlan - 1);
    gAt = gPlan;
    char line[128];
    for (const char* at = gPlan; nextLine(at, line) && std::strncmp(line, "until ", 6);)
        if (!std::strncmp(line, "stage ", 6) && readStage(line + 6, gBoot)) {
            gAt = gBootEnd = at;
            std::strcpy(gUntil, "play");
            gPatience = 3600;
            break;
        }
    os::padScript(press);
}

// Film frames normally repeat on successive refreshes. Count gaps separately
// from repeated LCD buffers so a running game cannot hide a stalled decoder.
void movieFrame(unsigned frame, unsigned total) {
    if (!gTest || !total) return;
    if (!seen("movie")) {
        log("movie at step %u: frame %u of %u\n", gSteps, frame, total);
        reached("movie");
    }
    if (!gSampleEnd) return;
    if (!gMovie.draws) {
        gMovie.first = frame;
        gMovie.total = total;
    } else if (frame != gMovie.last) {
        gMovie.skipped += (frame + total - gMovie.last - 1) % total;
    }
    ++gMovie.draws;
    gMovie.last = frame;
}

unsigned doingNumber() { return unsigned(gDoing); }
void doing(char* text, std::size_t size) { doingText(gDoing, text, size); }

// From a scene in which nobody has chosen a file yet: the change that the choice of a file ends with.
static bool enter(scene_class* from, const char* stage, int room, int point, int layer) {
    dComIfGp_offEnableNextStage();
    dComIfGp_setNextStage(stage, s16(point), s8(room), s8(layer));
    if (!fopScnM_ChangeReq(from, fpcNm_PLAY_SCENE_e, fpcNm_OVERLAP0_e, 5)) return false;
    dComIfGs_resetDan();
    dComIfGs_setRestartRoomParam(0);
    mDoAud_setSceneName(dComIfGp_getNextStageName(), dComIfGp_getNextStageRoomNo(), dComIfGp_getNextStageLayer());
    // The opening leaves an ear for the sounds of the world where its camera was; there was none.
    static Vec ear{10000000.0f, 10000000.0f, 10000000.0f};
    mDoAud_getCameraInfo(&ear, j3dSys.getViewMtx(), 0);
    return true;
}

bool go(const char* stage, int room, int point, int layer) {
    if (fopOvlpM_IsPeek()) return false;
    if (fpcM_SearchByName(fpcNm_PLAY_SCENE_e)) {
        if (dComIfGp_isEnableNextStage()) return false;
        dComIfGp_setNextStage(stage, s16(point), s8(room), s8(layer));
        return true;
    }
    for (int name : {fpcNm_TITLE_SCENE_e, fpcNm_OPENING_SCENE_e, fpcNm_OPENING2_SCENE_e, fpcNm_NAME_SCENE_e, fpcNm_NAMEEX_SCENE_e})
        if (base_process_class* scene = fpcM_SearchByName(s16(name))) {
            dComIfGs_init();
            dComIfGp_itemDataInit();
            return enter(reinterpret_cast<scene_class*>(scene), stage, room, point, layer);
        }
    return false;
}

Numbers numbers() { return gNumbers; }
unsigned steps() { return gSteps; }

} // namespace harness

using namespace harness;

// ---- What the game calls ------------------------------------------------------------------------------------------

extern "C" {

void pc_harness_init(int, char*[]) {}
void pc_aurora_init(int, char*[]) {}
int pc_camera_override(float* eye, float* center) {
    if (bot::view(eye, center)) return 1;
    if (gCamera.on) std::copy(gCamera.eye, gCamera.eye + 3, eye), std::copy(gCamera.center, gCamera.center + 3, center);
    return gCamera.on;
}
void pc_pad_feed() {}
void pc_pad_read_done() {}
unsigned pc_frame_count() { return gSteps; }

int pc_doing_watched(int what, int profile) {
    if (gTimeActors && gSampleEnd) {
        countTo();
        if (gTimedDepth < std::size(gActorStart)) {
            gActorStart[gTimedDepth] = os::milliseconds();
            gChildTime[gTimedDepth] = 0;
        }
        ++gTimedDepth;
    }
    const int before = gDoing;
    gDoing = what << 16 | profile;
    if (gTrace && unsigned(profile) < std::size(gTraced) && (gSteps < gTraceAll || !(gTraced[profile] >> what & 1))) {
        gTraced[profile] |= u8(1u << what);
        char text[64];
        doingText(gDoing, text, sizeof text);
        log("step %u: %s\n", gSteps, text);
        port::flushLog();
    }
    return before;
}
void pc_done_watched(int before) {
    if (gTimeActors && gSampleEnd) countTo();
    if (gTimeActors && gTimedDepth && --gTimedDepth < std::size(gActorStart)) {
        const double elapsed = os::milliseconds() - gActorStart[gTimedDepth];
        if (gTimedDepth) gChildTime[gTimedDepth - 1] += elapsed;
        const double own = elapsed - gChildTime[gTimedDepth];
        const unsigned kind = unsigned(gDoing) >> 16, index = unsigned(gDoing) & 65535;
        if (kind < std::size(kDoing) && index < std::size(kProcesses)) {
            auto& c = costsByAction[kind][index];
            c.total += float(own);
            ++c.calls;
        }
        if (own > gLongestTime) gLongestTime = own, gLongestActor = gDoing;
    }
    gDoing = before;
}
const char* pc_painting(const char* part) {
    const char* previous = gPainting;
    if (gTimeActors && gSampleEnd) {
        countTo();
        const double now = os::milliseconds();
        closePaintPhase(now);
        paintBegan = now;
    }
    gPainting = part;
    if (part && gSteps < gTraceAll) {
        log("step %u: paint %s\n", gSteps, part);
        port::flushLog();
    }
    return previous;
}

void pc_perf_begin(int phase) { gPhaseStart[phase] = os::milliseconds(); }
void pc_perf_end(int phase) { gPhase[phase] = float(os::milliseconds() - gPhaseStart[phase]); }

void pc_frame_begin() {
    gStepStart = os::milliseconds();
    os::turn();  // Include input and lower-screen publication in the CPU budget.
    gLongestTime = 0;
    gLongestActor = 0;
    turn();
}
void pc_frame_end() {
    if (gTimeActors && gSampleEnd) countTo(), closePaintPhase(os::milliseconds());
    gPainting = nullptr;
    os::finishLcd();
    if (gSteps < gTraceAll) log("step %u: painted\n", gSteps), port::flushLog();
    const float blocked = frame::blocked();
    const float game = float(os::milliseconds() - gStepStart) - blocked, paint = gPhase[PC_PERF_PAINTER] - blocked;
    const render::Numbers n = render::numbers();
    if (gSampleEnd) {
        gSamples[gSampled++] = {game, paint, n.buildMs, n.gpuMs};
        const unsigned slot = frame::length() == 2 ? 1 : 0;
        ++gStepCount[slot];
        gStepPeak[slot] = std::max(gStepPeak[slot], game);
        // Always count every late presentation and peak. Bound only the
        // diagnostic strings so an overloaded CPU is not also flooding the SD.
        const bool detail = gTimeActors || gSampled <= 5 || gSampled % 60 == 0;
        if (detail && (n.late != gLastLate || game > 33.f)) {
            char actor[64];
            doingText(gLongestActor, actor, sizeof actor);
            log("pace %s +%u: %u repeats; game %.2f input %.2f audio %.2f world %.2f build %.2f GPU %.2f wait %.2f ms; %s %.2f ms\n",
                gSampleName, gSampled, n.late - gLastLate, double(game), double(gPhase[PC_PERF_CPD_READ]),
                double(gPhase[PC_PERF_AUD_EXECUTE]), double(gPhase[PC_PERF_GAME] - blocked), double(n.buildMs),
                double(n.gpuMs), double(blocked), gTimeActors ? actor : "actor timing off", gLongestTime);
        }
        gLastLate = n.late;
        // Its paint and its waits say where to look; reads of the same time stand before it.
        if (detail && game > 33.f) log("%.0f ms: a long step, %.1f ms, %.1f of them painting; %.1f blocked by the picture before\n", os::milliseconds(), double(game), double(paint), double(blocked));
        if (gSampled >= gSampleEnd) endMeasure();
        else if (gTimeActors) os::countStep();
    }
    gSumGame += game, gSumPaint += paint, gMostGame = std::max(gMostGame, game);
    ++gSteps;
    gSummedPictures += frame::length();
    if (++gSummed == 30) {
        const double now = os::milliseconds();
        const float wall = float(now - gSummedFrom) / 1000;
        Numbers& s = gNumbers;
        s = {gSumGame / 30, gSumPaint / 30, n.buildMs, n.gpuMs, gMostGame, gSteps, n.late, n.lost, n.draws, n.triangles};
        // Count presentations on the LCD. A completed step can still have both
        // pictures queued, and catching up on logic does not refresh the LCD.
        if (n.refreshTick > gSummedTick && gSummedTick)
            s.pictures = float(double(n.pictures - gSummedShown) * 268111856.0 / double(n.refreshTick - gSummedTick));
        s.speed = float(gSummedPictures) / 59.83f / wall, s.stepLength = float(gSummedPictures) / 30 / 0.05983f;
        s.stage = dComIfGp_getStartStageName(), s.room = dComIfGp_roomControl_getStayNo(), s.layer = dComIfGp_getStartStageLayer();
        if (const fopAc_ac_c* player = dComIfGp_getPlayer(0)) s.place[0] = player->current.pos.x, s.place[1] = player->current.pos.y, s.place[2] = player->current.pos.z;
        unsigned* free = s.heaps;
        for (JKRHeap* heap : {JKRHeap::getSystemHeap(), static_cast<JKRHeap*>(mDoExt_getZeldaHeap()), static_cast<JKRHeap*>(mDoExt_getGameHeap()), static_cast<JKRHeap*>(mDoExt_getArchiveHeap()), static_cast<JKRHeap*>(mDoExt_getResidentHeap())})
            *free++ = heap ? unsigned(static_cast<JKRExpHeap*>(heap)->getTotalFreeSize()) / 1024 : 0;
        gSummedFrom = now, gSummedTick = n.refreshTick, gSummedShown = n.pictures, gSummedPictures = 0;
        gSumGame = gSumPaint = gMostGame = 0;
        gSummed = 0;
        if (gSteps % 300 == 0)
            log("step %u in \"%s\": game %.2f (most %.2f), paint %.2f, build %.2f, gpu %.2f ms; draws %u, late %u, lost %u\n", gSteps, gNumbers.stage, double(gNumbers.game), double(gNumbers.mostGame), double(gNumbers.paint), double(n.buildMs), double(n.gpuMs), n.draws, n.late, n.lost);
        if (gSteps % 300 == 0) {
            const mixer::Numbers m = mixer::numbers();
            log("  sound: %u parts, %u voices, peak %d, kinds %x, ways %x\n", m.parts, m.voices, m.peak, m.kinds, m.ways);
        }
    }
    frame::wait();
}

void pc_milestone(const char* name) { log("%.0f ms: %s\n", os::milliseconds(), name); }
void pc_heaps_created() {
    pc_milestone("the game's heaps are there");
    heaps();
    reached("heaps");
}
void pc_copydate_loaded(int status, const char* text) { log("the disc's date (%d): %s\n", status, text ? text : "none"); }
void pc_opening_scene_called() {
    lcd_effect::scene(lcd_effect::Scene::Opening);
    if (!seen("opening")) pc_milestone("the opening is asked for");
    reached("opening");
}
void pc_stage_created(const char* name, int room, int files, int hasDzs) {
    log("%.0f ms: stage %s made, room %d, %d files%s\n", os::milliseconds(), name, room, files, hasDzs ? "" : ", no stage data");
    heaps();
    if (gTrace) gTraceAll = gSteps + 40;
    reached("stage");
}
void pc_play_stage_started(const char* stage, int room, int point, int layer) {
    const bool intro = room == 44 && point == 206 && !std::strcmp(stage, "sea");
    lcd_effect::scene(intro ? lcd_effect::Scene::Arrival : lcd_effect::Scene::Playing);
    log("%.0f ms: play in %s, room %d, point %d, layer %d\n", os::milliseconds(), stage, room, point, layer);
    reached("play");
}
void pc_title_drawn() {
    lcd_effect::pictured();
    lcd_effect::scene(lcd_effect::Scene::Opening);
    if (!seen("title")) pc_milestone("the title is drawn");
    if (gTest && seen("movie") && !seen("title-return")) {
        log("title returned at step %u\n", gSteps);
        reached("title-return");
    }
    reached("title");
}
void pc_name_scene_drawn(int main, int card, int draw) {
    lcd_effect::scene(lcd_effect::Scene::Files);
    static int oldMain = -1, oldCard = -1, oldDraw = -1;
    if (gTest && (main != oldMain || card != oldCard || draw != oldDraw)) {
        log("file menu at step %u: main %d card %d draw %d\n", gSteps, main, card, draw);
        oldMain = main, oldCard = card, oldDraw = draw;
    }
    if (!seen("name")) pc_milestone("the choice of files is drawn");
    reached("name");
}

void pc_panic(const char* file, int line) {
    char detail[128];
    std::snprintf(detail, sizeof detail, "stopped at %s:%d", file ? file : "?", line);
    heaps();
    os::stop(detail);
}

} // extern "C"

void pc_wait_for_tick(unsigned ticks, unsigned short pictures) { frame::wait(ticks, pictures); }

// The logo scene has everything it loads. With a stage line the game starts there: the file of a new game, what the
// plan adds, and the change of scene that the choice of a file ends with.
static bool sAsked;
bool pc_logo_dvd_synced(dScnLogo_c* logo) {
    if (!gBoot.there) return false;
    if (sAsked || fopOvlpM_IsPeek()) return true;
    dComIfGs_init();
    dComIfGp_itemDataInit();
    char line[128];
    for (const char* at = gPlan; at < gBootEnd && nextLine(at, line);) run(line, true);
    sAsked = enter(logo, gBoot.name, gBoot.room, gBoot.point, gBoot.layer);
    return true;
}
void pc_logo_scene_created_hook() {
    lcd_effect::scene(lcd_effect::Scene::Logos);
    sAsked = false;
    pc_milestone("the logos are there");
}
