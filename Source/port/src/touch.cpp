#include "port/touch.hpp"
#include "port/lcd_effect.hpp"
#include "d/dolzel.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter.h"
#include "d/d_map.h"
#include "d/d_menu_fmapSv.h"
#include "d/d_kankyo_wether.h"
#include "SSystem/SComponent/c_math.h"
#include "d/d_item_data.h"
#include "port/image_room.h"
#include "m_Do/m_Do_audio.h"
#include "f_pc/f_pc_manager.h"
#include "render/native_format.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

namespace touch {
#include "touch_icons.inc"
static bool live() {
    auto *p = dComIfGp_getPlayer(0);
    return p && fopAcM_GetName(p) == fpcNm_PLAYER_e && !fpcM_IsCreating(fopAcM_GetID(p)) && dComIfGp_roomControl_getStayNo() >= 0;
}
static bool ready() {
    return live() && !dMenu_flag() && !dComIfGp_isEnableNextStage() && !dComIfGp_event_runCheck() && dComIfGs_getLife();
}
bool targeting(bool toggle) {
    if (!ready())
        return false;
    dComIfGs_setOptAttentionType(toggle ? 1 : 0);
    return true;
}
bool sound(int mode) {
    if (!ready() || mode < 0 || mode > 2)
        return false;
    dComIfGs_setOptSound(mode);
    mDoAud_setOutputMode(mode);
    OSSetSoundMode(mode ? OS_SOUND_MODE_STEREO : OS_SOUND_MODE_MONO);
    return true;
}
static bool valid(int i) { return (i >= 0 && i < 21) || (i >= 24 && i < 32) || (i >= 36 && i < 44) || (i >= 48 && i < 56); }
bool equip(int slot, int b) {
    if (!valid(slot) || b < 0 || b > 2 || !ready() || dComIfGs_getItem(slot) == 255)
        return false;
    if (slot == 4 || slot == 11 || slot == 18)
        return false; // Equip their contents, never the bags themselves.
    int old = dComIfGs_getSelectItem(b);
    for (int i = 0; i < 3; ++i)
        if (i != b && dComIfGs_getSelectItem(i) == slot) {
            dComIfGs_setSelectItem(i, old);
            dComIfGp_setSelectItem(i);
        }
    dComIfGs_setSelectItem(b, slot);
    dComIfGp_setSelectItem(b);
    return true;
}
bool openChart(const Treasure &t) {
    if (!ready() || !t.decoded || t.open || t.record < 1 || t.record > 51 || !dComIfGs_isGetCollectMap(t.record))
        return false;
    if (t.type == 0 && !dComIfGs_isCollectMapTriforce(t.record))
        return false;
    dComIfGs_onOpenCollectMap(t.record);
    return true;
}
// Copy only opened chart details. The original map menu can purge its archive,
// so never keep its pointers across game steps or publish them to the painter.
static void readSea(State &s) {
    s.charts = s.recovered = 0;
    if (s.sea) {
        const auto* player = dComIfGp_getPlayer(0);
        const auto project = [](float p) {
            return std::clamp(int((p + 350000.f) * (23.f / 100000.f)), 0, 160);
        };
        s.chartX = project(player->current.pos.x);
        s.chartY = project(player->current.pos.z);
        s.forwardX = int(cM_ssin(player->shape_angle.y) * 256);
        s.forwardY = int(cM_scos(player->shape_angle.y) * 256);
    }
    if (auto *wind = dKyw_get_wind_vec())
        s.wind = (unsigned(cM_atan2s(wind->x, wind->z)) + 4096) >> 13 & 7;
    auto *archive = dComIfGp_getFmapResArchive();
    if (!archive || dMenu_flag())
        return;
    auto *data = (aramCmapDatPat_t *)JKRGetResource('DATA', "CmapDat.bin", archive);
    if (!data || data->num < 1 || data->num > 64)
        return;
    const int sample = dComIfGs_getRandomSalvagePoint() & 3;
    for (int i = 0; i < data->num && s.charts < 49; i++) {
        const auto &p = data->pnt[i];
        int n = p.collectMapNo;
        if (n < 1 || n > 51 || p.gridNo < 1 || p.gridNo > 49 || p.cmapNo < 1 || p.cmapNo > 49 || !dComIfGs_isGetCollectMap(n))
            continue;
        bool complete = dComIfGs_isCompleteCollectMap(n);
        bool decoded = p.mapType != 0 || dComIfGs_isCollectMapTriforce(n);
        bool opened = complete || (decoded && dComIfGs_isOpenCollectMap(n));
        const auto &mark = p.salvagePnt[sample];
        s.treasure[s.charts++] = {opened ? p.gridNo - 1 : -1,
                                  p.cmapNo,
                                  p.mapType,
                                  sample,
                                  opened ? (int(mark.x) - int(mark.field_0x0)) * 60 / 10000 : 0,
                                  opened ? (int(mark.y) - int(mark.field_0x2)) * 60 / 10000 : 0,
                                  n,
                                  opened,
                                  complete,
                                  decoded};
        s.recovered += complete;
    }
    std::sort(s.treasure, s.treasure + s.charts, [](auto &a, auto &b) { return a.number < b.number; });
}
// The sea chart and floor pages do not consume gear, song data or button textures.
static void readInventory(State& s) {
    for (int i = 0; i < 56; i++) {
        int id = s.slots[i] = valid(i) ? int(dComIfGs_getItem(i)) : 255;
        s.counts[i] = 0;
        if (i >= 24 && i < 32 && (id == 0x1f || (id >= 0x45 && id <= 0x4b)))
            s.counts[i] = dComIfGs_getBeastNum(id == 0x1f ? 7 : id - 0x45);
        if (i >= 36 && i < 44 && id != 255)
            s.counts[i] = dComIfGs_getBaitNum(i - 36);
    }
    for (int i = 0; i < 3; ++i)
        s.gear[i] = dComIfGs_getSelectEquip(i);
    s.hp = dComIfGs_getLife();
    s.maxHp = dComIfGs_getMaxLife();
    s.wallet = dComIfGs_getRupeeMax();
    s.sound = dComIfGs_getOptSound();
    s.toggle = dComIfGs_getOptAttentionType() != 0;
    for (int i = 0; i < 8; ++i)
        s.shards[i] = dComIfGs_isTriforce(i);
    for (int i = 0; i < 3; ++i)
        s.pearls[i] = dComIfGs_isSymbol(i);
    icons(s);
    for (int i = 0; i < 3; i++)
        s.buttons[i] = dComIfGs_getSelectItem(i);
    s.bombs = dComIfGs_getBombNum();
    s.arrows = dComIfGs_getArrowNum();
    for (int i = 0; i < 6; i++)
        s.songs[i] = dComIfGs_isTact(i);
    for (int i = 0; i < 6; i++) {
        int j = 0;
        for (; s.songs[i] && j < 6; j++) {
            s32 dir = 0;
            if (!mDoAud_tact_getMelodyPattern(i, j, &dir) || unsigned(dir) > 4)
                break;
            s.pattern[i][j] = "CURDL"[dir];
        }
        s.pattern[i][j] = 0;
    }
}
void read(State &s, bool chart, int floor, bool local) {
    s.playing = live();
    s.ready = false;
    s.floor = 0;
    if (!s.playing)
        return;
    s.ready = ready();
    s.room = dComIfGp_roomControl_getStayNo();
    std::snprintf(s.stage, sizeof s.stage, "%.8s", dComIfGp_getStartStageName());
    s.sea = !std::strcmp(s.stage, "sea");
    s.rupees = dComIfGs_getRupee();
    if (chart && local) {
        // A local map never needs the 154x154 chart mask or the treasure
        // archive. During transitions that archive may be in the middle of unloading.
        if (s.sea) {
            if (auto *w = dKyw_get_wind_vec())
                s.wind = (unsigned(cM_atan2s(w->x, w->z)) + 4096) >> 13 & 7;
        } else {
            auto &stage = dComIfGp_getStage();
            const auto *info = stage.getFloorInfo();
            if (info && info->num)
                s.floor = s.current = dMap_GetFloorNoForDmap(&stage, s.room, dComIfGp_getPlayer(0)->current.pos.y);
        }
        return;
    }
    if (!chart) {
        readInventory(s);
        return;
    }
    for (int i = 0; i < 49; i++)
        s.known[i] = dComIfGs_isSaveArriveGrid(i);
    readSea(s);
    auto &stage = dComIfGp_getStage();
    auto *info = stage.getFloorInfo();
    if (s.sea || !info || !info->num)
        return;
    s.current = dMap_GetFloorNoForDmap(&stage, s.room, dComIfGp_getPlayer(0)->current.pos.y);
    s.lo = 255;
    s.hi = 0;
    const dStage_FloorInfo_dt_c *entries = info->m_entries;
    for (int i = 0; i < info->num; i++) {
        int n = entries[i].floorNo;
        s.lo = std::min(n, s.lo);
        s.hi = std::max(n, s.hi);
    }
    if (floor < s.lo || floor > s.hi)
        floor = s.current;
    char name[24];
    std::snprintf(name, sizeof name, "dmap%d.bti", floor);
    auto *img = (const native::Image *)dComIfG_getStageRes("Stage", name);
    if (!img || !(img->flags & native::ImageNumbers) || unsigned(img->width) * img->height > img->dataSize)
        return;
    s.map = dComIfGs_isDungeonItemMap();
    s.bossKey = dComIfGs_isDungeonItemBossKey();
    s.compass = dComIfGs_isDungeonItemCompass();
    unsigned char kind[16] = {};
    for (int i = 0; i < info->num; i++)
        if (entries[i].floorNo == floor) {
            for (int j = 0; j < 14; j++) {
                int room = entries[i].field_0x05[j];
                if (room >= 0)
                    kind[j + 1] = room == s.room && floor == s.current ? 3 : dComIfGs_isVisitedRoom(room) ? 2 : s.map ? 1 : 0;
            }
        }
    auto pixels = (const unsigned char *)img + img->data;
    for (int y = 0; y < 154; y++)
        for (int x = 0; x < 154; x++)
            s.rooms[y * 154 + x] = kind[pixels[(y * img->height / 154) * img->width + x * img->width / 154] & 15];
    s.floor = floor;
}
} // namespace touch

namespace lcd_effect {
namespace {

// These are pulses from the last picture, consumed once. In particular a
// skipped cut or a zero-length fade cannot leave a permanent dark screen.
Effect drawn{};
bool film;
Scene current = Scene::Logos;
unsigned freeSteps;
constexpr unsigned kTile = 32;
u16 weave[kTile * kTile];
bool haveWeave;

constexpr u16 rgb565(unsigned r, unsigned g, unsigned b) {
    return u16(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// cloth_piece01.bti is I4 on disc. Keep only a single small, immutable
// repeat so the menu archive can be released as soon as the game is done.
bool decodeWeave(const native::Image& image, unsigned light, unsigned shade) {
    using F = native::PixelFormat;
    if (image.format != F::L4 && image.format != F::LA4) return false;
    if (image.widthLog2 < 3 || image.widthLog2 > 10 || image.heightLog2 < 3 || image.heightLog2 > 10) return false;
    const unsigned w = 1u << image.widthLog2, h = 1u << image.heightLog2;
    if (image.dataSize < (image.format == F::L4 ? w * h / 2 : w * h)) return false;
    const auto* data = reinterpret_cast<const u8*>(&image) + image.data;
    for (unsigned x = 0; x < kTile; ++x) {
        for (unsigned y = 0; y < kTile; ++y) {
            const unsigned n = native::texelIndex(x * w / kTile, y * h / kTile, w);
            const unsigned t = image.format == F::L4 ? (data[n / 2] >> (4 * (n & 1))) & 15 : data[n] >> 4;
            const auto channel = [&](int shift) {
                return (((light >> shift) & 255) * t + ((shade >> shift) & 255) * (15 - t) + 7) / 15;
            };
            weave[x * kTile + y] = rgb565(channel(16), channel(8), channel(0));
        }
    }
    return true;
}

} // namespace

void filmFrame() { film = true; }

void pictured() {
    if (current == Scene::Logos) current = Scene::Opening, freeSteps = 0;
}

bool inPlay() { return current == Scene::Playing || current == Scene::Arrival; }

void scene(Scene next) {
    // The opening is asked for and loaded while the upper screen is still black.
    if (current == Scene::Logos && next == Scene::Opening) return;
    current = next;
    freeSteps = 0;
}

void menuCloth(const native::Image* image, unsigned light, unsigned shade, u8 alpha) {
    if (!haveWeave && image) haveWeave = decodeWeave(*image, light, shade);
    if (alpha) drawn = {rgb565(light >> 16, light >> 8 & 255, light & 255), alpha, haveWeave};
}

void applyCloth(const Effect& effect, u16* dst, const u16* src) {
    // Native LCD order, 240 successive pixels per column, bottom first.
    constexpr unsigned mask = 0x07e0f81f;
    const unsigned k = (effect.alpha + 4) >> 3;
    for (unsigned x = 0; x < 320; ++x) {
        const auto* column = weave + (x % kTile) * kTile;
        for (unsigned y = 0; y < 240; ++y) {
            const unsigned a = column[y % kTile], b = *src++;
            const unsigned fg = (a | (a << 16)) & mask, bg = (b | (b << 16)) & mask;
            const unsigned mix = ((fg * k + bg * (32 - k)) >> 5) & mask;
            *dst++ = u16(mix | (mix >> 16));
        }
    }
}

void fade(u8 r, u8 g, u8 b, u8 alpha) {
    if (alpha) drawn = {rgb565(r, g, b), alpha, false};
}

Effect sample() {
    static int dim;
    const auto mode = dComIfGp_event_getMode();
    const bool cinematic = mode == dEvtMode_DEMO_e || mode == dEvtMode_COMPULSORY_e ||
                           (dComIfGp_demo_get() && dComIfGp_demo_mode() == 1);
    // The opening event can be installed several steps after the player.
    // Do not flash the inventory between those two milestones.
    if (current == Scene::Arrival) {
        if (cinematic || !touch::ready()) freeSteps = 0;
        else if (++freeSteps >= 6) scene(Scene::Playing);
    }
    // File selection, card dialogs and name entry share the title backdrop.
    // Only gameplay can expose the touch panel, including between scene loads.
    const bool cover = film || current != Scene::Playing;
    if (current == Scene::Logos) {
        dim = 0, film = false, drawn = {};
        return {0, 255, false, true};
    }
    // Keep the controls faintly visible and ease back over ten game steps.
    dim = cover ? 0 : std::clamp(dim + (cinematic ? 18 : -18), 0, 180);
    Effect result = drawn;
    result.cover = cover;
    drawn = {};
    film = false;
    // A black scene change begins at the current dim level. A coloured
    // fade must still reach its exact final colour, even during a movie.
    if (dim && !result.cloth) {
        const unsigned a = result.alpha;
        const unsigned total = a + (dim * (255 - a) + 127) / 255;
        const unsigned c = result.color;
        if (c && total != a) {
            const unsigned scale = (a << 8) / total;
            result.color = u16((((c >> 11) * scale >> 8) << 11) |
                               ((((c >> 5) & 63) * scale >> 8) << 5) | ((c & 31) * scale >> 8));
        }
        result.alpha = u8(total);
    }
    return result;
}

} // namespace lcd_effect
