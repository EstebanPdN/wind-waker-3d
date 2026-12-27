// Rooms without a minimap can still have a fixed background collision
// mesh. Use only its ground faces, never moving actors or neighbouring rooms.
// The entire plan, including the arrow, is prepared on the game thread.
namespace minimap {
namespace {
struct RoomPlan {
    u32 owner;
    int room, floor;
    float centerX, centerZ, factor;
    bool usable;
};
RoomPlan plan;
constexpr float coordinateLimit = 1000000.0f;
bool bounded(const Vec& p) {
    return std::fabs(p.x) < coordinateLimit && std::fabs(p.y) < coordinateLimit && std::fabs(p.z) < coordinateLimit;
}

// Resolve the room's pointer against the live collision list before reading
// through it. daBg_c registers after creating its heap and releases on unload.
bool registered(dBgW* bg, int room, u32& owner) {
    if (!bg) return false;
    for (auto u = cBgS::UsedBegin(); u != cBgS::UsedEnd(); ++u) {
        if (u->bgw != bg) continue;
        if (unsigned(u->index) >= 256) return false;
        const auto& e = dComIfG_Bgsp()->m_chk_element[u->index];
        if (!e.ChkUsed() || e.m_bgw_base_ptr != bg || !e.m_actor_ptr || e.m_actor_id != u->pid ||
            fopAcM_GetID(e.m_actor_ptr) != u->pid || fopAcM_GetName(e.m_actor_ptr) != fpcNm_BG_e ||
            fopAcM_GetParam(e.m_actor_ptr) != unsigned(room)) return false;
        owner = u->pid;
        return bg->GetId() == u->index && (bg->mFlags & cBgW::GLOBAL_e) && !bg->ChkMoveBg();
    }
    return false;
}

struct XY { float x, y; };
XY projectRoom(const Vec& v) {
    return {side / 2 + (v.x - plan.centerX) * plan.factor, side / 2 + (v.z - plan.centerZ) * plan.factor};
}

// Sample at pixel centres. The same rule on every edge avoids cracks
// between triangles and leaves holes where there is no ground.
void fillGround(XY a, XY b, XY c, u16 fill) {
    if (a.y > b.y) std::swap(a, b);
    if (b.y > c.y) std::swap(b, c);
    if (a.y > b.y) std::swap(a, b);
    if (c.y <= a.y) return;
    const float slope = (c.x - a.x) / (c.y - a.y);
    auto half = [&](XY p, XY q) {
        int y = int(p.y + .5f), end = int(q.y + .5f);
        if (y >= end) return;
        const float dx = (q.x - p.x) / (q.y - p.y);
        for (; y < end; ++y) {
            int l = int(a.x + (y + .5f - a.y) * slope + .5f);
            int r = int(p.x + (y + .5f - p.y) * dx + .5f);
            if (l > r) std::swap(l, r);
            if (y >= 0 && y < side && l >= 0 && r <= side)
                std::fill(terrain + y * side + l, terrain + y * side + r, fill);
        }
    };
    half(a, b);
    half(b, c);
}

bool buildPlan(dBgW& bg, float low, float high) {
    const auto* data = bg.pm_bgd;
    const auto* vertices = bg.GetVtxTbl();
    if (!data || !bg.pm_tri || !vertices) return false;
    const int faces = data->m_t_num, count = data->m_v_num, groups = data->m_g_num, properties = data->m_ti_num;
    const cBgD_Tri_t* tris = data->m_t_tbl;
    const cBgD_Ti_t* info = data->m_ti_tbl;
    const cBgD_Grp_t* group = data->m_g_tbl;
    if (!tris || !info || !group || faces <= 0 || faces > original * original ||
        count < 3 || count > 65535 || properties <= 0 || properties > 65535 ||
        groups <= 0 || groups > 65535 || unsigned(bg.m_rootGrpIdx) >= unsigned(groups)) return false;

    // Reuse the minimap decoder's scratch storage for the selected indices.
    int used = 0;
    float x0 = coordinateLimit, z0 = coordinateLimit, x1 = -coordinateLimit, z1 = -coordinateLimit;
    for (int i = 0; i < faces; ++i) {
        if (!cBgW_CheckBGround(bg.pm_tri[i].m_plane.GetNP()->y)) continue;
        const auto& t = tris[i];
        const int a = t.vtx0, b = t.vtx1, c = t.vtx2, id = t.id;
        int g = t.grp;
        if (a >= count || b >= count || c >= count || id >= properties || g >= groups) return false;
        if (u32(info[id].m_info3) & 4) continue; // Link can pass through this face.
        // Match dBgW::ChkGrpThrough at the first child of the root. Water,
        // lava, poison and light volumes aren't floors.
        for (int depth = 0; g != bg.m_rootGrpIdx && int(group[g].m_parent) != bg.m_rootGrpIdx; ++depth) {
            g = group[g].m_parent;
            if (g >= groups || depth >= 32) return false;
        }
        if (u32(group[g].m_info) & 0x80700) continue;
        const auto& va = vertices[a];
        const auto& vb = vertices[b];
        const auto& vc = vertices[c];
        if (!bounded(va) || !bounded(vb) || !bounded(vc)) return false;
        if (std::max({va.y, vb.y, vc.y}) < low || std::min({va.y, vb.y, vc.y}) >= high) continue;
        x0 = std::min({x0, va.x, vb.x, vc.x});
        x1 = std::max({x1, va.x, vb.x, vc.x});
        z0 = std::min({z0, va.z, vb.z, vc.z});
        z1 = std::max({z1, va.z, vb.z, vc.z});
        source[used++] = u16(i);
    }
    if (!used || x1 - x0 < 1 || z1 - z0 < 1) return false;
    plan.centerX = (x0 + x1) * .5f;
    plan.centerZ = (z0 + z1) * .5f;
    plan.factor = (side - 32) / std::max(x1 - x0, z1 - z0);
    // Two colors of the original s128 room palette.
    const u16 floorColor = rgb(0, 132, 0), rim = rgb(132, 255, 132);
    std::fill_n(terrain, side * side, 0);
    for (int i = 0; i < used; ++i) {
        const auto& t = tris[source[i]];
        fillGround(projectRoom(vertices[t.vtx0]), projectRoom(vertices[t.vtx1]),
                   projectRoom(vertices[t.vtx2]), floorColor);
    }
    int area = 0;
    for (int y = 1; y < side - 1; ++y) {
        for (int x = 1; x < side - 1; ++x) {
            u16* p = terrain + y * side + x;
            if (!*p) continue;
            ++area;
            if (!p[-1] || !p[1] || !p[-side] || !p[side]) *p = rim;
        }
    }
    if (area < 32) return false;
    inkTerrain(false);
    return true;
}
} // namespace

bool roomPlan(Frame& out, bool zoom) {
    out.valid = false;
    if (!enabled || dComIfGp_isEnableNextStage()) return false;
    const int room = dStage_roomControl_c::getStayNo();
    if (unsigned(room) >= 64 || !dComIfGp_roomControl_checkStatusFlag(room, 0x10) ||
        dComIfGp_roomControl_checkStatusFlag(room, 0x04)) return false;
    auto* stage = dComIfGp_getStageStagInfo();
    if (!stage || dStage_stagInfo_GetSTType(stage) == dStageType_SEA_e) return false;
    auto* player = dComIfGp_getPlayer(0);
    if (!player || fopAcM_GetName(player) != fpcNm_PLAYER_e || fpcM_IsCreating(fopAcM_GetID(player)) ||
        player->current.roomNo != room || !bounded(player->current.pos)) return false;
    dBgW* bg = dStage_roomControl_c::getBgW(room);
    u32 owner;
    if (!registered(bg, room, owner)) return false;

    float low = -coordinateLimit, high = coordinateLimit;
    int floor = 0;
    if (auto* levels = getFloorInfo_WithRoom(room)) {
        const int n = levels->num;
        const dStage_FloorInfo_dt_c* entries = levels->m_entries;
        if (n < 0 || n > 64 || (n && !entries)) return false;
        // Same height intervals as dMap_GetFloorInfoDtP.
        while (floor + 1 < n && player->current.pos.y >= entries[floor + 1].field_0x00) ++floor;
        if (floor) low = entries[floor].field_0x00;
        if (floor + 1 < n) high = entries[floor + 1].field_0x00;
        if (!(high > low)) return false;
    }
    if (cachedRoom != roomPlanCache || plan.owner != owner || plan.room != room || plan.floor != floor) {
        cachedRoom = roomPlanCache;
        plan = {owner, room, floor, 0, 0, 0, false};
        plan.usable = buildPlan(*bg, low, high);
        planned = nullptr;
    }
    if (!plan.usable) return false;
    const auto at = projectRoom(player->current.pos);
    if (at.x < 8 || at.x >= side - 8 || at.y < 8 || at.y >= side - 8) return false;
    const float x = zoom ? side / 2 : at.x, y = zoom ? side / 2 : at.y;
    dMap_2DTri_c marker;
    marker.init(last.left + int(x / scale + .5f), last.top + int(y / scale + .5f),
                GXColor{255, 255, 0, 255}, 6.6f, 11, player->shape_angle.y);
    // Link stands still, or only his arrow moves over the same ground.
    static struct Shown { int left, top, x, y; s16 angle; bool zoom, operator==(const Shown&) const = default; } shown;
    static int from, to;                   // The rows of the last arrow
    const Shown now = {zoom ? int(at.x) - side / 4 : 0, zoom ? int(at.y) - side / 4 : 0, marker.mPosX - last.left, marker.mPosY - last.top, marker.mAngle, zoom};
    const bool same = planned == &out;
    planned = &out;
    out.coast = false;
    out.zoom = zoom;
    out.valid = true;
    if (same && now == shown) {
        out.from = out.to = 0;
        return true;
    }
    const bool ground = same && !zoom && !shown.zoom;
    shown = now;
    if (zoom) {
        const int left = int(at.x) - side / 4, top = int(at.y) - side / 4;
        for (int j = 0; j < side; j += 2) {
            u16* row = out.pixels + side * j;
            const int y = top + j / 2;
            for (int i = 0; i < side; i += 2) {
                const int x = left + i / 2;
                row[i] = row[i + 1] = unsigned(y) < side && unsigned(x) < side ? terrain[y * side + x] : 0;
            }
            memcpy(row + side, row, side * sizeof(u16));
        }
    } else if (ground) memcpy(out.pixels + from * side, terrain + from * side, (to - from) * side * sizeof(u16));
    else memcpy(out.pixels, terrain, sizeof terrain);
    const int first = ground ? from : 0, end = ground ? to : side;
    const int middle = int(Projection{}.y(marker.mPosY)), reach = int(marker.mScaleY * 1.04f) + 3; // As triangle() has them
    from = std::clamp(middle - reach, 0, side), to = std::clamp(middle + reach + 1, from, side);
    triangle(out, marker);
    out.from = short(std::min(first, from)), out.to = short(std::max(end, to));
    return true;
}
} // namespace minimap
