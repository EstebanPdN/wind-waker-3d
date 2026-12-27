/*
 * game_hooks.h - the larger host changes of the game tree, moved out of the decompiled files.
 *
 * The game keeps a one-line call under TARGET_PC and its original code in the #else branch. The bodies are in
 * Source/port/src. What the upstream desktop port does for 60 frames a second, lower-resolution mist or test
 * sweeps is not part of this port: those calls are empty here and vanish at compile time.
 *
 * C++ only, compiled like the game units; game types are forward-declared.
 */
#ifndef PC_GAME_HOOKS_H
#define PC_GAME_HOOKS_H

#include "helpers/endian.h"

/* ---- Logo scene (d_s_logo.cpp), Source/port/src/harness.cpp ------------------------------------------------ */

class dScnLogo_c;
/* dvdWaitDraw, once every load command has synced. True when a stage boot was requested instead of the title
   (the developer menu's "boot stage"); the opening scene is then not requested. */
bool pc_logo_dvd_synced(dScnLogo_c* i_this);
void pc_logo_scene_created_hook();
#if WW_3DS
// The card can be read both before and after the logo. Never let a GCI
// imported from another system override the language of this session.
extern "C" unsigned char OSGetLanguage(void);
inline unsigned char pc_pal_selection = 0xff;
inline unsigned char pc_card_pal_language(unsigned char) {
    const auto selected = __atomic_load_n(&pc_pal_selection, __ATOMIC_RELAXED);
    return selected < 5 ? selected : OSGetLanguage();
}
inline void pc_choose_pal_language(unsigned char selected) {
    if (selected < 5) __atomic_store_n(&pc_pal_selection, selected, __ATOMIC_RELAXED);
}
inline int pc_logo_pal_language(int, bool) { return pc_card_pal_language(0); }
#else
inline int pc_logo_pal_language(int game, bool) { return game; }
inline unsigned char pc_card_pal_language(unsigned char saved) { return saved; }
#endif

/* ---- Frame pacing (JFWDisplay.cpp), Source/port/src/frame.cpp ---------------------------------------------- */

/* waitForTick: waits out p1 ticks (or p2 retraces when p1 is 0). */
void pc_wait_for_tick(unsigned int p1, unsigned short p2);

/* ---- 60 presents a second: not in this port ------------------------------------------------------------------ */

inline int pc_frame_split() { return 0; }
inline void pc_paint_extra_begin() {}
inline void pc_paint_extra_end() {}
inline int pc_paint_is_extra() { return 0; }
inline void pc_frame_draw_end() {}

struct view_class;
inline void pc_fps60_camera_drawn(view_class*) {}
inline void pc_fps60_camera_reset() {}
inline void pc_fps60_view_begin(view_class*) {}
inline void pc_fps60_view_end() {}
inline void pc_fps60_paint_prepare(view_class*) {}

class J3DModel;
inline void pc_fps60_model_init(J3DModel*) {}
inline void pc_fps60_model_viewcalc(J3DModel*) {}
inline void pc_fps60_models_draw_begin() {}
inline void pc_fps60_models_draw_end() {}
inline void pc_fps60_painting(int) {}
inline int pc_fps60_models_skin_delta(J3DModel*, float (*)[4]) { return 0; }
inline void pc_fps60_packet_mtx(const void*, const float m[3][4], float out[3][4]) {
    __builtin_memcpy(out, m, sizeof(float) * 12);
}
inline const float* pc_fps60_paint_floats(const void*, const float* cur, unsigned int) { return cur; }
inline float pc_fps60_sea_t() { return 0.0f; }

class JPAEmitterManager;
class JPABaseEmitter;
class JPABaseParticle;
inline void pc_fps60_particles_register(JPAEmitterManager*, JPABaseParticle*, unsigned int, JPABaseEmitter*,
                                        unsigned int) {}
inline int pc_fps60_particles_emitter_begin(JPABaseEmitter*) { return 0; }
inline void pc_fps60_particles_emitter_end(JPABaseEmitter*) {}
inline void pc_fps60_particles_emitter_turn(JPABaseEmitter*, float*) {}
inline float pc_fps60_particles_strip_shift(JPABaseEmitter*) { return 0.0f; }
inline const float* pc_fps60_line_positions(const void*, int, const float* cur, const float*, unsigned int) {
    return cur;
}
inline unsigned char pc_fps60_blur_rate(unsigned char rate, const float m[3][4], float out[3][4]) {
    __builtin_memcpy(out, m, sizeof(float) * 12);
    return rate;
}

/* ---- Collision data (c_bg_s.cpp), Source/port/src/hooks.cpp ------------------------------------- */

class cBgD_t;
/* cBgS::ConvDzb, the first time a DZB is seen: table offsets become pointers, the vertex table host-order. */
void cBgS_PcConvDzbTables(cBgD_t* pbgd);

/* ---- HUD (d_meter.cpp) ---------------------------------------------------------------------------------------- */

struct fopMsgM_pane_class;
short dMeter_pcLerpS16(float v43, float v169);
void dMeter_pcAspectHIO();
void dMeter_pcSetAlphaShifted(fopMsgM_pane_class* i_pane);

/* ---- Audio init data (JAIInitData.cpp), Source/port/src/hooks.cpp ---------------------------------- */

namespace JAInter { namespace BankWave { struct initOnCode_s; } }
/* JaiInit.aaf's bank or wave-system list at `list` as a host table with a zero terminator; *words is the number of
   list words before the list's own terminator. */
JAInter::BankWave::initOnCode_s* JAIPcMakeInitOnCodeTable(BE(u32)* list, int* words);

/* ---- Letter sorting (d_a_npc_bmsw.cpp, J3DDrawBuffer.cpp): a desktop test, not in this port ------------------- */

class J3DMatPacket;
inline bool pc_mail_sort_start() { return false; }
inline bool pc_mail_sort_throw() { return false; }
inline void pc_mail_sort_merged(J3DMatPacket*, J3DMatPacket*) {}

/* f_pc_node_req.cpp defines it (a scene request is queued); nothing here calls it. */
int pc_fpcNdRq_pending();

#endif /* PC_GAME_HOOKS_H */
