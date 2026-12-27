#include "port/player_bot.hpp"

#include "port/harness.hpp"
#include "port/host.hpp"
#include "port/log.hpp"

#include "d/dolzel.h"
#include "d/d_camera.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/actor/d_a_player_main.h"
#include "f_op/f_op_actor_iter.h"
#include "f_op/f_op_actor_mng.h"
#include "f_op/f_op_camera_mng.h"
#include "f_op/f_op_overlap_mng.h"
#include "f_pc/f_pc_name.h"
#include "dolphin/pad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bot {
namespace {

using port::log;

constexpr float kTurn = 6.2831853f;
float angleOf(s16 a) { return float(a) * (kTurn / 65536); }

// ---- The camera that goes along ----

struct { bool on; float distance, height, look, way, turn; } gFollow;

daPy_lk_c* link() {
    fopAc_ac_c* p = dComIfGp_getPlayer(0);
    if (!p || fopAcM_GetName(p) != fpcNm_PLAYER_e || fpcM_IsCreating(fopAcM_GetID(p))) return nullptr;
    return static_cast<daPy_lk_c*>(p);
}

// ---- What there is to do ----

enum class Kind { Lift, Enemy, Talk, Sign, Chest, Door, Boat };
constexpr const char* kKinds[]{"pot", "enemy", "person", "sign", "chest", "door", "boat"};

bool kindOf(fopAc_ac_c* a, Kind& kind) {
    if (fpcM_IsCreating(fopAcM_GetID(a))) return false;
    switch (fopAcM_GetName(a)) {
    case fpcNm_TSUBO_e: case fpcNm_STONE_e: case fpcNm_Obj_Barrel_e: case fpcNm_Obj_Barrel2_e: case fpcNm_BOKO_e: kind = Kind::Lift; return true;
    case fpcNm_KANBAN_e: kind = Kind::Sign; return true;
    case fpcNm_TBOX_e: kind = Kind::Chest; return true;
    case fpcNm_SHIP_e: kind = Kind::Boat; return true;
    case fpcNm_KNOB00_e: case fpcNm_DOOR10_e: case fpcNm_DOOR12_e: kind = Kind::Door; return true;
    }
    if (fopAcM_GetGroup(a) == fopAc_ENEMY_e) { kind = Kind::Enemy; return true; }
    if (fopAcM_GetGroup(a) == fopAc_NPC_e && a->attention_info.flags & (fopAc_Attn_ACTION_SPEAK_e | fopAc_Attn_LOCKON_TALK_e)) { kind = Kind::Talk; return true; }
    return false;
}

struct Search { const daPy_lk_c* from; float best; fopAc_ac_c* found; Kind kind; };
constexpr unsigned kDone = 48;
fpc_ProcID gDone[kDone];
unsigned gDoneCount, gDid[std::size(kKinds)];
bool isDone(fopAc_ac_c* a) { return std::find(gDone, gDone + gDoneCount, fopAcM_GetID(a)) != gDone + gDoneCount; }

void* nearer(void* actor, void* data) {
    auto* a = static_cast<fopAc_ac_c*>(actor);
    auto& s = *static_cast<Search*>(data);
    Kind kind;
    if (!kindOf(a, kind) || isDone(a)) return nullptr;
    const float x = a->current.pos.x - s.from->current.pos.x, y = a->current.pos.y - s.from->current.pos.y, z = a->current.pos.z - s.from->current.pos.z;
    if (std::fabs(y) > 260) return nullptr;
    float away = std::sqrt(x * x + z * z);
    if (kind == Kind::Boat) away += 2500;
    if (kind == Kind::Door) away += 4000;                       // It leads out of here: last
    // Not the same all the time.
    away += 350.f * float(std::min(gDid[int(kind)], 4u));
    if (away < s.best && away < 6500) s.best = away, s.found = a, s.kind = kind;
    return nullptr;
}

// ---- One thing after the other ----

struct Pad { u16 buttons; float x, y, cx, cy; } gPad;
char gName[24];
int gOnly = -1;                                                 // Of the shows a few and this one item, for the tour of every room
unsigned gLeft, gAt, gActStep, gAct, gShots, gStuck, gTalked;
float gLastAway;
fpc_ProcID gGoal = fpcM_ERROR_PROCESS_ID_e;
Kind gKind;
bool gClose, gLifted;
unsigned gActed, gAroundSteps, gBoat;
float gAroundWay, gSide = 1;
// Of the whole time in this place.
struct { unsigned samples; float pictures, worst, build, gpu, mostGpu, game; } gPace;

void picture(const char* what) {
    char name[48];
    std::snprintf(name, sizeof name, "%s_%02u_%s", gName, gShots++, what);
    const daPy_lk_c* p = link();
    log("bot %s: doing %d at %.0f %.0f %.0f, life %d, room %d\n", name, p ? p->debugCurProc() : -1, p ? p->current.pos.x : 0.f, p ? p->current.pos.y : 0.f,
        p ? p->current.pos.z : 0.f, int(dComIfGs_getLife()), int(dComIfGp_roomControl_getStayNo()));
    os::savePicture(name);
}

// The stick for a direction of the world; the game turns it by its camera.
void steer(float way, float much = 1) {
    const float a = way - angleOf(dCam_getControledAngleY(dComIfGp_getCamera(0)));
    // JUTGamePad: angle = atan2(x, -y), and the player adds half a turn.
    gPad.x = -std::sin(a) * much, gPad.y = std::cos(a) * much;
}

// Whether one can go some steps that way: ground, not much lower or higher, and no water over it.
bool ground(const daPy_lk_c* p, float way) {
    for (float ahead : {70.f, 150.f}) {
        dBgS_GndChk check;
        cXyz at(p->current.pos.x + ahead * std::sin(way), p->current.pos.y + 90, p->current.pos.z + ahead * std::cos(way));
        check.SetPos(&at);
        const float height = dComIfG_Bgsp()->GroundCross(&check);
        if (height < p->current.pos.y - 110 || height > p->current.pos.y + 85) return false;
    }
    return true;
}
// As near to that way as the ground lets him; false: nowhere.
bool steerSafely(const daPy_lk_c* p, float way, float much = 1) {
    if (dComIfGp_checkPlayerStatus0(0, daPyStts0_SWIM_e)) return steer(way), true;
    for (float turn : {0.f, 0.35f, 0.7f, 1.05f, 1.4f, 1.8f, 2.2f, 2.7f, 3.14f})
        for (float side : {gSide, -gSide})
            if (ground(p, way + turn * side)) {
                if (turn > 0.5f) gSide = side;           // Stays with the side it has chosen
                steer(way + turn * side, much);
                return true;
            }
    return false;
}

void next() { ++gAct, gActStep = 0; }

bool hold(unsigned from, unsigned to, u16 buttons) {
    if (gActStep < from || gActStep >= to) return false;
    gPad.buttons |= buttons;
    return true;
}

// The shows at the beginning: how he looks, and everything he can do anywhere.
bool show(daPy_lk_c* p) {
    const float ahead = angleOf(p->shape_angle.y);
    // On the tour every room gets a face, a run and one of the others.
    if (gOnly >= 0 && !gActStep && (gAct == 1 || (gAct >= 3 && gAct <= 6 && gAct != 3 + unsigned(gOnly) % 4))) { ++gAct; return true; }
    switch (gAct) {
    case 0:                                                     // His face, near
        if (!gActStep) follow(95, 25, 0, 78);
        if (gActStep == 12) picture("face");
        if (gActStep == 40) picture("face2");
        if (gActStep == 41) next();
        break;
    case 1:
        if (!gActStep) follow(110, 20, 55, 75);
        if (gActStep == 10) picture("faceside");
        if (gActStep == 11) follow(260, 60, -30, 50);
        if (gActStep == 24) picture("front");
        if (gActStep == 25) next();
        break;
    case 2:                                                     // Runs in a circle, seen from in front and then from behind
        if (!gActStep) follow(330, 90, 0, 60);
        steerSafely(p, ahead + 0.35f);
        if (gActStep == 22) picture("run"), followOff();
        if (gActStep == 60) picture("run2");
        if (gActStep == 90) next();
        break;
    case 3:                                                     // Rolls
        steerSafely(p, ahead + 0.1f);
        hold(12, 14, PAD_BUTTON_A), hold(40, 42, PAD_BUTTON_A);
        if (gActStep == 18) picture("roll");
        if (gActStep == 64) next();
        break;
    case 4:                                                     // The sword: three cuts, then the turning one
        hold(4, 6, PAD_BUTTON_B), hold(14, 16, PAD_BUTTON_B), hold(24, 26, PAD_BUTTON_B), hold(60, 92, PAD_BUTTON_B);
        if (gActStep == 8) picture("cut");
        if (gActStep == 28) picture("cut3");
        if (gActStep == 96) picture("spin");
        if (gActStep == 120) next();
        break;
    case 5:                                                     // Shield, and to the side while looking ahead
        hold(4, 34, PAD_TRIGGER_R);
        if (gActStep == 20) picture("shield");
        hold(44, 100, PAD_TRIGGER_L);
        if (gActStep >= 50 && gActStep < 62) steer(ahead + 1.57f);
        hold(62, 64, PAD_BUTTON_A);
        if (gActStep >= 60 && gActStep < 66) steer(ahead + 1.57f);
        if (gActStep == 68) picture("hop");
        if (gActStep == 105) next();
        break;
    case 6:                                                     // The camera goes once around him, up and down
        if (gActStep < 80) gPad.cx = 1;
        else if (gActStep < 100) gPad.cy = 0.8f;
        else if (gActStep < 130) gPad.cy = -0.8f;
        if (gActStep == 30) picture("around1");
        if (gActStep == 60) picture("around2");
        if (gActStep == 128) picture("around3");
        if (gActStep == 140) next();
        break;
    default: return false;
    }
    return true;
}

// The items on X, Y and Z.
bool items(daPy_lk_c* p) {
    static constexpr struct { u8 item; const char* name; unsigned held; } kItems[]{
        {dItemNo_BOOMERANG_e, "boomerang", 16}, {dItemNo_BOMB_BAG_e, "bomb", 3}, {dItemNo_BOW_e, "bow", 24}, {dItemNo_HOOKSHOT_e, "hookshot", 20},
        {dItemNo_SKULL_HAMMER_e, "hammer", 3}, {dItemNo_DEKU_LEAF_e, "leaf", 3}, {dItemNo_GRAPPLING_HOOK_e, "rope", 14}, {dItemNo_TELESCOPE_e, "telescope", 4}};
    static unsigned at;
    if (gAct == 7) at = 0, gAct = 8, gActStep = 0;
    if (gAct != 8) return false;
    while (!gActStep && at < std::size(kItems) && (!dComIfGs_checkGetItem(kItems[at].item) || (gOnly >= 0 && at != unsigned(gOnly) % std::size(kItems)))) ++at;
    if (at >= std::size(kItems)) { next(); return false; }
    const auto& i = kItems[at];
    if (!gActStep) {
        dComIfGs_setBombNum(30), dComIfGs_setArrowNum(30), dComIfGs_setMagic(dComIfGs_getMaxMagic());
        for (int slot = 0; slot < dInvSlot_ItemLast_e; ++slot)
            if (dComIfGs_getItem(slot) == i.item) dComIfGs_setSelectItem(dItemBtn_X_e, u8(slot)), dComIfGp_setSelectItem(dItemBtn_X_e);
    }
    hold(6, 6 + i.held, PAD_BUTTON_X);
    if (gActStep == 5 + i.held) picture(i.name);
    if (i.item == dItemNo_BOMB_BAG_e) {                         // Carried, then thrown
        hold(40, 42, PAD_BUTTON_A);
        if (gActStep == 44) picture("bombthrow");
        if (gActStep == 130) picture("bang");
    }
    if (gActStep == 12 + i.held) picture("itemafter");
    if (i.item == dItemNo_TELESCOPE_e || i.item == dItemNo_BOW_e || i.item == dItemNo_HOOKSHOT_e || i.item == dItemNo_GRAPPLING_HOOK_e || i.item == dItemNo_BOOMERANG_e)
        hold(44, 46, PAD_BUTTON_B), hold(56, 58, PAD_BUTTON_B);
    if (gActStep == (i.item == dItemNo_BOMB_BAG_e ? 140u : 70u)) ++at, gActStep = unsigned(-1);
    (void)p;
    return true;
}

// Talks, readings, new things and everything else in which the game leads: press on until it is over.
bool event() {
    if (!dComIfGp_event_runCheck()) { gTalked = 0; return false; }
    ++gTalked;
    if (gTalked == 14 || gTalked == 60 || gTalked == 180) picture("event");
    if (gTalked % 12 < 2) gPad.buttons |= gTalked % 60 < 48 ? PAD_BUTTON_A : PAD_BUTTON_B;
    return true;
}

void finish(const char* how) {
    log("bot %s: %s %s, %u so far\n", gName, kKinds[int(gKind)], how, gDid[int(gKind)]);
    if (gDoneCount < kDone) gDone[gDoneCount++] = gGoal;
    gGoal = fpcM_ERROR_PROCESS_ID_e;
}

// To the nearest thing that was not touched yet, and what one does with it.
void explore(daPy_lk_c* p) {
    fopAc_ac_c* a = gGoal == fpcM_ERROR_PROCESS_ID_e ? nullptr : fopAcM_SearchByID(gGoal);
    if (!a && gGoal != fpcM_ERROR_PROCESS_ID_e) {
        picture("gone");
        finish("is gone");
    }
    if (!a) {
        Search s{p, 1e9f, nullptr, Kind::Lift};
        fopAcIt_Judge(nearer, &s);
        if (!s.found) {                                         // Nothing left: wander about
            steerSafely(p, angleOf(p->shape_angle.y) + ((gAt / 70) & 1 ? 0.12f : -0.09f) + (p->speedF < 2 && gAt % 20 < 4 ? 2.f : 0.f));
            if (gAt % 150 == 75) picture("wander");
            hold(0, 0, 0);
            if (gAt % 60 < 2) gPad.buttons |= PAD_BUTTON_A;
            return;
        }
        a = s.found, gGoal = fopAcM_GetID(a), gKind = s.kind;
        gActStep = 0, gStuck = 0, gLastAway = 1e9f, gClose = gLifted = false, gActed = 0, gAroundSteps = 0, gBoat = 0;
        ++gDid[int(gKind)];
        log("bot %s: to a %s (%d) at %.0f %.0f %.0f\n", gName, kKinds[int(gKind)], fopAcM_GetName(a), a->current.pos.x, a->current.pos.y, a->current.pos.z);
    }
    const float x = a->current.pos.x - p->current.pos.x, z = a->current.pos.z - p->current.pos.z, away = std::sqrt(x * x + z * z), way = std::atan2(x, z);
    const float reach = gKind == Kind::Enemy ? 130 : gKind == Kind::Talk ? 110 : gKind == Kind::Chest || gKind == Kind::Door ? 90 : gKind == Kind::Boat ? 170 : 78;
    if (!gClose) {
        if (away < reach) gClose = true, gActed = 0;
        else if (gActStep > 420) { finish("not reached"); return; }
        else {
            if (gActStep % 20 == 19) {                          // A wall in between: around it, to one side and then the other
                if (away > gLastAway - 25) ++gStuck, gAroundSteps = 14 + 6 * gStuck, gAroundWay = gStuck & 1 ? 1.2f : -1.2f;
                gLastAway = away;
            }
            if (gStuck > 5) { picture("stuck"); finish("behind something"); return; }
            if (gAroundSteps) --gAroundSteps;
            if (gKind == Kind::Boat && away < 500) steer(way);   // It lies in the water
            else if (!steerSafely(p, way + (gAroundSteps ? gAroundWay : 0.f), away > 200 ? 1.f : 0.55f)) steer(way);
            if (gActStep == 45) picture("walk");
            return;
        }
    }
    const unsigned t = gActed++;
    const auto tap = [&](unsigned at, u16 button) { if (t >= at && t < at + 2) gPad.buttons |= button; };
    switch (gKind) {
    case Kind::Lift:
        // One is broken with the sword, the next is lifted, carried and thrown.
        if (gDid[0] & 1) {
            if (t < 4) steer(way, 0.4f);
            tap(5, PAD_BUTTON_B), tap(16, PAD_BUTTON_B), tap(27, PAD_BUTTON_B);
            if (t == 9) picture("potcut");
            if (t == 60) finish("stays whole");
        } else {
            if (t < 5) steer(way, 0.4f);
            tap(7, PAD_BUTTON_A);
            if (t == 32) picture("potlift");
            if (t > 36 && t < 60) steer(way + 2.2f);
            if (t == 52) picture("potcarry");
            tap(62, PAD_BUTTON_A);
            if (t == 68) picture("potthrow");
            if (t == 95) finish("thrown");
        }
        break;
    case Kind::Enemy:
        gPad.buttons |= PAD_TRIGGER_L;
        if (away > 140) steer(way);
        for (unsigned n = 6; n < 300; n += 11) tap(n, n % 55 == 50 ? PAD_BUTTON_A : PAD_BUTTON_B);
        if (t == 10 || t == 60 || t == 140 || t == 240) picture("fight");
        if (t == 300) finish("fought");
        break;
    case Kind::Talk:
    case Kind::Sign:
        if (t < 6) steer(way, 0.4f);
        tap(9, PAD_BUTTON_A);
        if (t == 40) finish("spoken to");
        break;
    case Kind::Chest:
        if (t < 8) steer(way, 0.4f);
        tap(12, PAD_BUTTON_A);
        if (t == 60) picture("chest"), finish("opened");
        break;
    case Kind::Boat: {
        // Aboard, away under sail in curves, a bomb from the cannon, the crane, and off again.
        const bool aboard = dComIfGp_checkPlayerStatus0(0, daPyStts0_SHIP_RIDE_e);
        if (!aboard) {
            if (t % 16 < 2) gPad.buttons |= PAD_BUTTON_A;
            if (t % 16 > 4) steer(way, 0.6f);
            if (t == 160) finish("not boarded");
            if (t < 160) break;
        }
        if (aboard && gBoat++ == 0) picture("aboard");
        if (!aboard) break;
        const auto use = [&](unsigned at, u8 item) {
            if (gBoat != at) return;
            for (int slot = 0; slot < dInvSlot_ItemLast_e; ++slot)
                if (dComIfGs_getItem(slot) == item) dComIfGs_setSelectItem(dItemBtn_X_e, u8(slot)), dComIfGp_setSelectItem(dItemBtn_X_e);
        };
        const auto push = [&](unsigned at, u16 button) { if (gBoat >= at && gBoat < at + 3) gPad.buttons |= button; };
        use(10, dItemNo_SAIL_e), push(20, PAD_BUTTON_X);
        if (gBoat > 40 && gBoat < 420) gPad.x = std::sin(float(gBoat) * 0.02f);
        for (unsigned n : {60u, 130u, 200u, 300u, 400u}) if (gBoat == n) picture("sail");
        for (unsigned n = 240; n < 420; n += 60) push(n, PAD_TRIGGER_R);                    // Jumps
        push(425, PAD_BUTTON_A);
        use(450, dItemNo_BOMB_BAG_e), push(460, PAD_BUTTON_X), push(500, PAD_BUTTON_X), push(530, PAD_BUTTON_X);
        for (unsigned n : {480u, 508u, 545u}) if (gBoat == n) picture("cannon");
        push(570, PAD_BUTTON_B);
        use(590, dItemNo_GRAPPLING_HOOK_e), push(600, PAD_BUTTON_X), push(625, PAD_BUTTON_X);
        for (unsigned n : {618u, 700u}) if (gBoat == n) picture("crane");
        push(760, PAD_BUTTON_B), push(790, PAD_BUTTON_B);
        if (gBoat == 820) picture("boatend"), finish("sailed");
        break;
    }
    case Kind::Door:
        if (t < 8) steer(way, 0.4f);
        tap(11, PAD_BUTTON_A);
        if (t == 24) picture("door");
        if (t == 80) finish("tried");
        break;
    }
}

} // namespace

void follow(float distance, float height, float degrees, float look, float turn) {
    const daPy_lk_c* p = link();
    // The side is chosen now and stays, so that he turns before the camera.
    gFollow = {true, distance, height, look, (p ? angleOf(p->shape_angle.y) : 0) + degrees * (kTurn / 360), turn * (kTurn / 360)};
}
void followOff() { gFollow.on = false; }
bool view(float* eye, float* center) {
    const daPy_lk_c* p = gFollow.on ? link() : nullptr;
    if (!p) return false;
    static unsigned last;
    if (last != render::step()) last = render::step(), gFollow.way += gFollow.turn;
    const cXyz& at = p->current.pos;
    center[0] = at.x, center[1] = at.y + gFollow.look, center[2] = at.z;
    eye[0] = at.x + gFollow.distance * std::sin(gFollow.way), eye[1] = at.y + gFollow.look + gFollow.height, eye[2] = at.z + gFollow.distance * std::cos(gFollow.way);
    return true;
}

void play(const char* name, unsigned steps, int only) {
    gOnly = only;
    std::snprintf(gName, sizeof gName, "%s", name);
    gLeft = steps, gAt = gAct = gActStep = gShots = gDoneCount = gTalked = 0;
    gGoal = fpcM_ERROR_PROCESS_ID_e;
    gPace = {};
    gPace.worst = 99;
    std::fill(std::begin(gDid), std::end(gDid), 0u);
}
bool playing() { return gLeft != 0; }

void step() {
    gPad = {};
    if (!gLeft) return;
    if (gAt && gAt % 30 == 0) {
        const auto n = harness::numbers();
        ++gPace.samples;
        gPace.pictures += n.pictures, gPace.build += n.build, gPace.gpu += n.gpu, gPace.game += n.game;
        gPace.worst = std::min(gPace.worst, n.pictures), gPace.mostGpu = std::max(gPace.mostGpu, n.gpu);
    }
    ++gAt;
    daPy_lk_c* p = link();
    if (p && !fopOvlpM_IsPeek()) {
        if (dComIfGs_getLife() < 8) dComIfGs_setLife(dComIfGs_getMaxLife());
        // The shows wait while the game leads.
        if (!event()) {
            const unsigned act = gAct, at = gActStep;
            if (!show(p) && !items(p)) explore(p);
            if (gAct == act && gActStep == at) ++gActStep;
            else if (gActStep == unsigned(-1)) gActStep = 0;
        }
    }
    if (!--gLeft) {
        followOff();
        const float n = float(std::max(gPace.samples, 1u));
        log("bot %s done: %u pictures; %.2f a second, at least %.1f; step %.2f, build %.2f, gpu %.2f, most %.2f ms; pots %u enemies %u persons %u signs %u chests %u doors %u boats %u\n",
            gName, gShots, gPace.pictures / n, gPace.worst, gPace.game / n, gPace.build / n, gPace.gpu / n, gPace.mostGpu,
            gDid[0], gDid[1], gDid[2], gDid[3], gDid[4], gDid[5], gDid[6]);
    }
}

void press(PADStatus* s) {
    if (!gLeft) return;
    const auto stick = [](float v) { return s8(std::clamp(v, -1.f, 1.f) * 100); };
    s->button |= gPad.buttons;
    if (gPad.x || gPad.y) s->stickX = stick(gPad.x), s->stickY = stick(gPad.y);
    if (gPad.cx || gPad.cy) s->substickX = stick(gPad.cx), s->substickY = stick(gPad.cy);
    if (gPad.buttons & PAD_TRIGGER_L) s->triggerLeft = 255;
    if (gPad.buttons & PAD_TRIGGER_R) s->triggerRight = 255;
}

} // namespace bot
