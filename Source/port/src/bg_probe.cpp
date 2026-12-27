// The plan's word "probe": asks the game's collision thousands of random questions at the present place, and compares
// each answer, bit by bit, with that of the original's walk over all 256 elements and all their groups.
#include "port/bg_probe.hpp"
#include "port/log.hpp"

#include "d/dolzel.h"
#include "d/d_bg_s_acch.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_bg_s_lin_chk.h"
#include "d/d_bg_s_roof_chk.h"
#include "d/d_bg_s_spl_grp_chk.h"
#include "d/d_bg_w.h"
#include "d/d_com_inf_game.h"

#include <cstring>

namespace bg_probe {
namespace {

u32 gSeed;
f32 part() { return f32((gSeed = gSeed * 1664525u + 1013904223u) >> 8) / f32(1 << 24); }

// ---- As the original does it ----

template <class Test, class Leaf> bool walk(cBgW& w, int grp, int depth, cBgS_GrpPassChk* pass, const Test& test, const Leaf& leaf) {
    if (w.ChkGrpThrough(grp, pass, depth)) return false;
    if (!test(w.pm_grp[grp].aab)) return false;
    bool ret = false;
    const cBgD_Grp_t* table = w.pm_bgd->m_g_tbl;
    const u16 tree = table[grp].m_tree_idx;
    if (tree != 0xFFFF && leaf(w, tree)) ret = true;
    for (int child = table[grp].m_first_child; child != 0xFFFF; child = table[child].m_next_sibling)
        if (walk(w, child, depth + 1, pass, test, leaf)) ret = true;
    return ret;
}
template <class F> void each(F&& f) {
    cBgS_ChkElm* const all = dComIfG_Bgsp()->m_chk_element;
    for (int i = 0; i < 256; ++i)
        if (all[i].ChkUsed() && all[i].m_bgw_base_ptr->GetVtxTbl() != NULL) f(i, all[i]);
}

bool groundIn(cM3dGAab& box, cBgS_GndChk& c) { return box.CrossY(c.GetPointP()) && box.UnderPlaneYUnder(c.GetPointP()->y) && !box.TopPlaneYUnder(c.GetNowY()); }
bool ground(cBgW& w, int i, cBgS_GndChk& c) {
    const cBgD_Tree_t& tree = w.pm_bgd->m_tree_tbl[i];
    bool ret = false;
    if (tree.mFlag & 1) {
        const cBgW_BlkElm& block = w.pm_blk[tree.mBlock];
        if (c.GetGndPrecheck() && block.ground != 0xFFFF && w.RwgGroundCheckGnd(block.ground, &c)) ret = true;
        if (c.GetWallPrecheck() && block.wall != 0xFFFF && w.RwgGroundCheckWall(block.wall, &c)) ret = true;
        return ret;
    }
    for (int n : {2, 3, 6, 7, 0, 1, 4, 5}) {
        const int child = tree.mChild[n];
        if (child != 0xFFFF && groundIn(w.m_nt_tbl[child], c) && ground(w, child, c)) ret = true;
    }
    return ret;
}

// ---- The questions ----

struct Answer { u32 bits[4]; int element, polygon; };
bool operator!=(const Answer& a, const Answer& b) { return std::memcmp(&a, &b, sizeof a) != 0; }
Answer answer(cBgS_PolyInfo& p, const cXyz& at) {
    Answer a{};
    std::memcpy(a.bits, &at, 12);
    a.element = p.GetBgIndex(), a.polygon = p.GetPolyIndex();
    return a;
}

unsigned gWrong[5], gHits[5];
constexpr const char* kKinds[5]{"ground", "line", "roof", "water", "wall"};
void compare(int kind, const Answer& now, const Answer& original) {
    if (original.element != 256 && original.element != 0xFFFF && original.element >= 0) ++gHits[kind];
    if (now != original && gWrong[kind]++ < 5)
        port::log("probe: %s differs: element %d polygon %d, original %d %d\n", kKinds[kind], now.element, now.polygon, original.element, original.polygon);
}

void checkFloor(dBgS& bg, cXyz at, dBgS_GndChk& a, dBgS_GndChk& b) {
    a.SetPos(&at), b.SetPos(&at);
    b.SetNowY(-G_CM3D_F_INF);
    b.ClearPi();
    b.mWallPrecheck = b.mFlag & 2, b.mGndPrecheck = b.mFlag & 1;
    each([&](int i, cBgS_ChkElm& e) {
        if (!b.ChkSameActorPid(e.m_actor_id) && walk(*e.m_bgw_base_ptr, e.m_bgw_base_ptr->m_rootGrpIdx, 1, b.GetGrpPassChk(), [&](cM3dGAab& box) { return groundIn(box, b); }, [&](cBgW& w, int tree) { return ground(w, tree, b); }))
            b.SetActorInfo(i, e.m_bgw_base_ptr, e.m_actor_id);
    });
    const Answer original = answer(b, cXyz(b.GetNowY(), 0, 0));
    for (int repeat = 0; repeat < 2; ++repeat) {
        const float y = bg.GroundCross(&a);
        compare(0, answer(a, cXyz(y, 0, 0)), original);
    }
}

void ask(cXyz at, cXyz to) {
    dBgS& bg = *dComIfG_Bgsp();
    fopAc_ac_c* player = dComIfGp_getPlayer(0);
    {
        dBgS_ObjGndChk a, b;
        checkFloor(bg, at, a, b);
        // Keep the point and the objects. Change one filter at a time, then
        // the query height. Repeat every test to exercise both cache paths.
        a.OffWall(), b.OffWall();
        checkFloor(bg, at, a, b);
        a.OnWaterGrp(), b.OnWaterGrp();
        checkFloor(bg, at, a, b);
        a.ClrObj(), b.ClrObj();
        a.SetLink(), b.SetLink();
        checkFloor(bg, at, a, b);
        cXyz lower = at;
        lower.y -= 100.0f;
        checkFloor(bg, lower, a, b);
    }
    {
        dBgS_ObjLinChk a, b;
        a.Set(&at, &to, NULL), b.Set(&at, &to, NULL);
        bg.LineCross(&a);
        b.ClearPi();
        b.ClrHit();
        each([&](int i, cBgS_ChkElm& e) {
            if (b.ChkSameActorPid(e.m_actor_id)) return;
            b.PreCalc();
            if (walk(*e.m_bgw_base_ptr, e.m_bgw_base_ptr->m_rootGrpIdx, 1, b.GetGrpPassChk(), [&](cM3dGAab& box) { return box.Cross(b.GetLinP()); }, [&](cBgW& w, int tree) { return w.LineCheckRp(&b, tree); }))
                b.SetActorInfo(i, e.m_bgw_base_ptr, e.m_actor_id);
        });
        compare(1, answer(a, a.GetCross()), answer(b, b.GetCross()));
    }
    {
        dBgS_ObjRoofChk a, b;
        a.SetPos(at), b.SetPos(at);
        const f32 y = bg.RoofChk(&a);
        b.SetNowY(G_CM3D_F_INF);
        b.ClearPi();
        each([&](int i, cBgS_ChkElm& e) {
            auto& own = static_cast<dBgW&>(*e.m_bgw_base_ptr);
            if (!b.ChkSameActorPid(e.m_actor_id) &&
                walk(own, own.m_rootGrpIdx, 1, b.GetGrpPassChk(), [&](cM3dGAab& box) { return box.CrossY(b.GetPosP()) && box.UnderPlaneYUnder(b.GetNowY()) && !box.TopPlaneYUnder(b.GetPosP()->y); },
                    [&](cBgW& w, int tree) { return static_cast<dBgW&>(w).RoofChkRp(&b, tree); }))
                b.SetActorInfo(i, e.m_bgw_base_ptr, e.m_actor_id);
        });
        compare(2, answer(a, cXyz(y, 0, 0)), answer(b, cXyz(b.GetNowY(), 0, 0)));
    }
    {
        dBgS_WtrChk a, b;
        a.Set(at, at.y + 2000), b.Set(at, at.y + 2000);
        bg.SplGrpChk(&a);
        b.Init();
        each([&](int i, cBgS_ChkElm& e) {
            auto& own = static_cast<dBgW&>(*e.m_bgw_base_ptr);
            if (!b.ChkSameActorPid(e.m_actor_id) &&
                walk(own, own.m_rootGrpIdx, 1, b.GetGrpPassChk(), [&](cM3dGAab& box) { return box.CrossY(b.GetPosP()) && box.UnderPlaneYUnder(b.GetRoof()) && !box.TopPlaneYUnder(b.GetHeight()); },
                    [&](cBgW& w, int tree) { return static_cast<dBgW&>(w).SplGrpChkRp(&b, tree); }))
                b.SetActorInfo(i, e.m_bgw_base_ptr, e.m_actor_id);
        });
        compare(3, answer(a, cXyz(a.GetHeight(), 0, 0)), answer(b, cXyz(b.GetHeight(), 0, 0)));
    }
    if (player) {
        // Somebody of Link's size who walks a step from `at`.
        dBgS_ObjAcch a, b;
        dBgS_AcchCir ringA, ringB;
        ringA.SetWall(30, 35), ringB.SetWall(30, 35);
        cXyz old = at, placeA = at, placeB = at;
        cXyz speed(20 * part() - 10, 0, 20 * part() - 10);
        placeA += speed, placeB += speed;
        a.Set(&placeA, &old, player, 1, &ringA, &speed, NULL, NULL), b.Set(&placeB, &old, player, 1, &ringB, &speed, NULL, NULL);
        bg.WallCorrect(&a);
        b.CalcWallRR();
        b.CalcMovePosWork();
        for (int before = 0; before < 3; ++before)
            each([&](int i, cBgS_ChkElm& e) {
                auto& own = static_cast<dBgW&>(*e.m_bgw_base_ptr);
                b.SetNowActorInfo(i, e.m_bgw_base_ptr, e.m_actor_id);
                if (!b.ChkSameActorPid(e.m_actor_id) && own.ChkPriority(before))
                    walk(own, own.m_rootGrpIdx, 1, b.GetGrpPassChk(), [&](cM3dGAab& box) { return box.Cross(b.GetWallBmdCylP()); }, [&](cBgW& w, int tree) { return static_cast<dBgW&>(w).WallCorrectRp(&b, tree); });
            });
        compare(4, answer(ringA, placeA), answer(ringB, placeB));
    }
}

} // namespace

bool run(unsigned questions) {
    fopAc_ac_c* player = dComIfGp_getPlayer(0);
    if (!player) return port::log("probe: there is no player\n"), false;
    gSeed = 1;
    std::memset(gWrong, 0, sizeof gWrong), std::memset(gHits, 0, sizeof gHits);
    unsigned used = 0;
    each([&](int, cBgS_ChkElm&) { ++used; });
    for (unsigned n = 0; n < questions; ++n) {
        // Around the player, or around one of the things of the place.
        cXyz middle = player->current.pos, half(1500, 600, 1500);
        const unsigned chosen = unsigned(part() * float(used)) + 1;
        unsigned at = 0;
        if (n & 1) each([&](int, cBgS_ChkElm& e) {
            if (++at != chosen) return;
            const cM3dGAab& box = *e.m_bgw_base_ptr->GetRootBox();
            middle = (*box.GetMinP() + *box.GetMaxP()) * 0.5f;
            half = (*box.GetMaxP() - *box.GetMinP()) * 0.55f;
        });
        const auto place = [&] { return cXyz(middle.x + half.x * (2 * part() - 1), middle.y + half.y * (2 * part() - 1), middle.z + half.z * (2 * part() - 1)); };
        const cXyz from = place();
        ask(from, place());
    }
    unsigned wrong = 0;
    for (int k = 0; k < 5; ++k) wrong += gWrong[k];
    port::log("probe in %s: %u positions, ten ground tests each, %u things; hits: ground %u, line %u, roof %u, water %u, wall %u; %u answers differ\n", dComIfGp_getStartStageName(), questions, used, gHits[0], gHits[1], gHits[2],
        gHits[3], gHits[4], wrong);
    return !wrong;
}

} // namespace bg_probe
