// The two sizes of the GameCube minimap on the lower LCD. Called between
// steps, before the game can reuse any of the room or marker objects.
namespace minimap {
namespace {
using Map = dMap_c;
constexpr int original = 120;
// 1/32 subtexel steps, with the sample at the pixel centre.
constexpr int overviewStep = original * 32 / side, detailStep = original * 16 / side;
static_assert(overviewStep * side == original * 32 && detailStep * side == original * 16);
constexpr float scale = float(side) / original;
bool enabled;
struct Snapshot {
    int room, floor, left, top;
    int doors, chests, enemies, friends;
    bool ship, restart, player, cursor, zoom;
    float x, z;
};
Snapshot last{-1};
constexpr int roomPlanCache = -2;
int cachedRoom = -1, cachedFloor;
bool cachedZoom;
const ResTIMG* cachedOverview;
u16 cachedBackground;
float cachedX, cachedZ;
u16 terrain[side * side];
u16 source[original * original];

// Only the caller's persistent frame owns the composed pixels. Reuse it
// for a quiet overview, never for scrolling detail or an animated cursor.
// Compare the inputs the two marker painters use, not object bytes (padding,
// dispatch pointers) or a hash that could alias another marker position.
struct TriangleKey {
    int x, y;
    s16 angle;
    float width, height;
    bool player;
    bool operator==(const TriangleKey&) const = default;
};
struct ShipKey {
    const ResTIMG* image;
    float x, y, width, height;
    s16 angle;
    u16 tint;
    bool opaque;
    bool operator==(const ShipKey&) const = default;
};
struct Overview {
    int dx, dy;
    bool player, restart, ship, sailing;
    TriangleKey here, start;
    ShipKey boat;
    bool operator==(const Overview&) const = default;
};
Overview previous;
Frame* composed;
Frame* planned;                            // The frame that holds the last room plan

void reset() {
    last.room = cachedRoom = -1;
    composed = nullptr;
    cachedOverview = nullptr;
}

// initPoint clears the counters after each step. The objects themselves
// remain in place until the next draw, so remember just the counts.
void finish() {
    auto* r = Map::getNowRoom();
    if (!r || !Map::isEnableDispMap() || r->getRoomNo() != dComIfGp_roomControl_getStayNo()) {
        // A room without a map will report this every step. Its collision
        // plan stays cached until the owner, floor or stage changes.
        last.room = -1;
        composed = nullptr;
        if (cachedRoom != roomPlanCache) cachedRoom = -1;
        return;
    }
    last = {r->getRoomNo(), r->getNowDspFloorNo(), Map::mDispPosLeftUpX, Map::mDispPosLeftUpY,
            Map::mDoorNum, Map::mTboxNum, Map::mDrawPointCntEnemy, Map::mPointFriendNum,
            Map::mDrawPointCntShip != 0, Map::mDrawPointRestartCnt != 0,
            Map::mDrawPointCntPlayer != 0, Map::mDrawPointCntAgbCursor != 0,
            Map::mMapDispMode == MAP_DISP_FULL, Map::mNowCenterX, Map::mNowCenterZ};
}

unsigned rgb(unsigned r, unsigned g, unsigned b) {
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}
unsigned color(GXColor c) { return rgb(c.r, c.g, c.b); }

// Interpolate all three channels at once, in 5-bit fractions.
inline u16 mix565(unsigned a, unsigned b, unsigned t) {
    constexpr unsigned mask = 0x07e0f81f;
    const unsigned l = (a | (a << 16)) & mask, r = (b | (b << 16)) & mask;
    const unsigned v = ((l * (32 - t) + r * t) >> 5) & mask;
    return u16(v | (v >> 16));
}

// Turn the two authored shades into ink on the map page. Only the terrain
// is treated here. The game still controls visibility, positions and icons.
// The original decoding scratch has room for one byte per destination pixel.
void inkTerrain(bool coast) {
    static_assert(sizeof source >= side * side);
    auto* mask = reinterpret_cast<u8*>(source);
    for (int i = 0; i < side * side; ++i) {
        const unsigned p = terrain[i];
        const unsigned g = (p >> 5) & 63, b = p & 31;
        mask[i] = (coast ? g + 3 < b : (p & 0xffdf) == 0 || g < 9) ? 0 : g < 44 ? 1 : 2;
    }
    // A fine contour along the outer shore, a lighter second line in
    // shallow water, and faint hatching on the ground inside a room.
    const u16 land = coast ? rgb(136,151,92) : rgb(211,160,88);
    const u16 light = coast ? rgb(208,198,119) : rgb(247,217,151);
    const u16 ink = rgb(109,67,32);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const int i = y * side + x;
            const u8 m = mask[i];
            const u8 l = x ? mask[i-1] : m, r = x+1 < side ? mask[i+1] : m;
            const u8 t = y ? mask[i-side] : m, d = y+1 < side ? mask[i+side] : m;
            if (!m) {
                // Zero leaves the original parchment fully exposed.
                terrain[i] = (l || r || t || d) ? (coast ? rgb(245,233,192) : rgb(173,121,67))
                                               : (coast ? seaWash : 0);
            } else if (!l || !r || !t || !d) {
                terrain[i] = ink;
            } else if (m == 1 && (l == 2 || t == 2 || r == 2 || d == 2)) {
                terrain[i] = coast ? rgb(94,115,65) : rgb(143,91,39);
            } else {
                const u16 fill = m == 1 ? land : light;
                terrain[i] = !coast && ((x+y) % 6 == 0) ? mix565(fill,ink,6) : fill;
            }
        }
    }
}

// The converter preserves the 120x120 overview at its full resolution.
// Expand once per room/floor. A scrolling sea sector only offsets the copy.
bool expand(const native::Image& im, u16 bg) {
    using F = native::PixelFormat;
    if (im.width != original || im.height != original || im.widthLog2 != 7 || im.heightLog2 != 7 ||
        im.dataSize < (128 * 128) * (im.format == F::RGBA8 ? 4 : 2)) return false;
    const auto* p = reinterpret_cast<const u8*>(&im) + im.data;
    for (int y = 0; y < original; ++y) {
        for (int x = 0; x < original; ++x) {
            const unsigned i = native::texelIndex(x, 127 - y, 128);
            unsigned v = reinterpret_cast<const u16*>(p)[i];
            if (im.format == F::RGBA8) {
                const u8* px = p + i * 4;
                v = mix565(bg, rgb(px[3], px[2], px[1]), (px[0] + 4) >> 3);
            } else if (im.format == F::RGBA5551) {
                v = v & 1 ? (v & 0xffc0) | ((v >> 1) & 31) | ((v >> 5) & 32) : bg;
            } else if (im.format == F::RGBA4) {
                v = mix565(bg, rgb((v >> 12) * 17, (v >> 8 & 15) * 17, (v >> 4 & 15) * 17), (v & 15) * 32 / 15);
            } else if (im.format != F::RGB565) return false;
            source[y * original + x] = v;
        }
    }
    for (int y = 0; y < side; ++y) {
        const int sy = std::clamp(y * overviewStep + overviewStep / 2 - 16, 0, (original - 1) * 32 - 1);
        const u16* row = source + (sy >> 5) * original;
        for (int x = 0; x < side; ++x) {
            const int sx = std::clamp(x * overviewStep + overviewStep / 2 - 16, 0, (original - 1) * 32 - 1);
            const u16* p0 = row + (sx >> 5);
            const u16* p1 = p0 + original;
            terrain[y * side + x] = mix565(mix565(p0[0], p0[1], sx & 31), mix565(p1[0], p1[1], sx & 31), sy & 31);
        }
    }
    return true;
}

void whole(Frame& out, int dx, int dy, u16 bg) {
    if (dx == 0 && dy == 0) {
        memcpy(out.pixels, terrain, sizeof terrain);
        return;
    }
    std::fill_n(out.pixels, side * side, bg ? seaWash : 0);
    if (std::abs(dx) >= side || std::abs(dy) >= side) return;
    for (int y = std::max(0, -dy); y < std::min(side, side - dy); ++y)
        memcpy(out.pixels + y * side + std::max(0, -dx), terrain + (y + dy) * side + std::max(0, dx),
               (side - std::abs(dx)) * sizeof(u16));
}

// Same AMP tile numbers and mirror bits as dMap_2DAGBScrDsp_c::compose.
// The 3DS package keeps each 8x8 tile as 4x4 premultiplied texels.
bool detail(dMap_RoomInfo_c& room, u16 bg) {
    const auto* amp = room.field_0x8c.field_0x4;
    const auto* im = room.field_0x8c.mImg;
    const float units = room.getStageMapInfoCmPDot();
    if (!amp || !im || !(im->flags & native::ImageTiles) || !(units > 0)) return false;
    const int across = amp->field_0x30, down = amp->field_0x31;
    const unsigned offset = mDoLib_cnvind32(amp->field_0x34);
    const int bytes = room.field_0x8c.getMapDtSize();
    if (bytes <= 0 || offset < sizeof(*amp) || (offset & 1) || offset > unsigned(bytes) ||
        unsigned(across * down * 2) > unsigned(bytes) - offset) return false;
    const auto* map = reinterpret_cast<const u16*>(reinterpret_cast<const u8*>(amp) + offset);
    const auto* tiles = reinterpret_cast<const u8*>(im) + im->data;
    const float x0 = (room.getMap1Width() * .5f + (last.x - room.getStageMapInfoMap1_XC()) / units) * .5f - 30.5f;
    const float y0 = (room.getMap1Height() * .5f + (last.z - room.getStageMapInfoMap1_ZC()) / units) * .5f - 30.5f;
    const int x1 = int(std::floor(x0)), y1 = int(std::floor(y0));
    constexpr int pitch = 62;
    for (int y = 0; y < pitch; ++y) {
        const unsigned v = unsigned(y1 + y);
        for (int x = 0; x < pitch; ++x) {
            const unsigned u = unsigned(x1 + x);
            u16& c = source[y * pitch + x];
            c = bg;
            if (u >= unsigned(across * 4) || v >= unsigned(down * 4)) continue;
            // AMP records and their indices are little-endian on 3DS.
            const unsigned info = map[(v >> 2) * across + (u >> 2)];
            const unsigned number = info & 1023;
            if (number >= im->dataSize / 64) continue;
            const unsigned pos = native::texelIndex(u & 3, 3 - (v & 3), 8);
            const unsigned turn = (info & 1024 ? 5 : 0) | (info & 2048 ? 10 : 0);
            const auto* p = tiles + number * 64 + (pos ^ turn) * 4;
            c = rgb(p[3], p[2], bg ? std::min(255, p[1] + 255 - p[0]) : p[1]);
        }
    }
    // Use the same field of view at both resolutions. Reuse horizontal filtering
    // across neighbouring output rows instead of four taps for every pixel.
    const int startX = int((x0 - x1) * 32) + detailStep/2, startY = int((y0 - y1) * 32) + detailStep/2;
    u16 rows[2][side];
    int next = 0;
    for (int y = 0, t = startY; y < side; ++y, t += detailStep) {
        const int r = t >> 5;
        for (; next <= r + 1; ++next) {
            const u16* src = source + next * pitch;
            for (int x = 0, s = startX; x < side; ++x, s += detailStep)
                rows[next & 1][x] = mix565(src[s >> 5], src[(s >> 5) + 1], s & 31);
        }
        for (int x = 0; x < side; ++x)
            terrain[y * side + x] = mix565(rows[r & 1][x], rows[1 - (r & 1)][x], t & 31);
    }
    return true;
}

bool playerColor(const dMap_2DTri_c& p) {
    return p.mColor.r == 255 && p.mColor.g == 255 && !p.mColor.b;
}
TriangleKey triangleKey(const dMap_2DTri_c& p) {
    return {p.mPosX - last.left, p.mPosY - last.top, p.mAngle, p.mScaleX, p.mScaleY, playerColor(p)};
}
Overview overview(int dx, int dy, bool sailing) {
    Overview key{dx, dy, last.player, last.restart, last.ship, sailing};
    if (last.player) key.here = triangleKey(Map::mCursor);
    if (last.restart) key.start = triangleKey(Map::mPointRestart);
    if (last.ship) {
        const auto& p = Map::mShip;
        key.boat = {p.mImage, p.mPosX - last.left, p.mPosY - last.top, p.mWidth, p.mHeight,
                    p.mRotZ, u16(color(p.mColorW)), p.field_0x58 != 0};
    }
    return key;
}

struct Projection {
    float step = scale, x0 = 0, y0 = 0;
    float x(float value) const { return x0 + (value - last.left) * step; }
    float y(float value) const { return y0 + (value - last.top) * step; }
};

Projection offshore(Frame& out, int dx, int dy) {
    const auto& p = Map::mCursor;
    const CoastView v = CoastView::fit((p.mPosX-last.left)*scale + dx, (p.mPosY-last.top)*scale + dy);
    std::fill_n(out.pixels, side * side, seaWash);
    // Sample the already inked overview. Never shrink the navigation icons.
    u8 sample[side];
    for (int i = 0; i < v.size; ++i)
        sample[i] = (i*side + side/2) / v.size;
    for (int y = 0; y < v.size; ++y) {
        const auto* src = terrain + sample[y]*side;
        auto* dst = out.pixels + (v.y+y)*side + v.x;
        for (int x = 0; x < v.size; ++x) dst[x] = src[sample[x]];
    }
    return {float(v.size)/original,v.project(dx,v.x),v.project(dy,v.y)};
}

void triangle(Frame& out, const dMap_2DTri_c& p, Projection view = {}) {
    const float x = view.x(p.mPosX), y = view.y(p.mPosY);
    const float a = JMASCos(p.mAngle), b = JMASSin(p.mAngle);
    const bool player = playerColor(p);
    const float size = player ? 1.04f : .78f;
    const float w = p.mScaleX * size, h = p.mScaleY * size;
    const u16 c = player ? rgb(198,49,29) : rgb(39,109,124);
    const int reach = int(h) + 3;
    for (int j = std::max(0, int(y) - reach); j <= std::min(side - 1, int(y) + reach); ++j)
        for (int i = std::max(0, int(x) - reach); i <= std::min(side - 1, int(x) + reach); ++i) {
            const float u = (i + .5f - x) * a - (j + .5f - y) * b;
            const float v = (j + .5f - y) * a + (i + .5f - x) * b;
            const float edge = std::min(v + h * .5f, (h - v) * (.57735027f * w / h) - std::fabs(u));
            if (edge >= -1.5f) {
                const u16 line = rgb(80,44,20);
                out.pixels[j * side + i] = edge < -.45f ? line : edge < .6f ? rgb(255,238,176) : c;
            }
        }
}

// Ship, chests and doors use the game's I4 masks from Always.arc.
void icon(Frame& out, const dMap_2DT2_c& p, Projection view) {
    const auto* im = p.mImage;
    if (!im || im->format != native::PixelFormat::LA4 || p.mWidth <= 0 || p.mHeight <= 0 ||
        im->widthLog2 > 10 || im->heightLog2 > 10 || im->widthLog2 < 3 || im->heightLog2 < 3 ||
        im->width > (1u << im->widthLog2) || im->height > (1u << im->heightLog2) ||
        im->dataSize < (1u << (im->widthLog2 + im->heightLog2))) return;
    const u8* data = reinterpret_cast<const u8*>(im) + im->data;
    const float x = view.x(p.mPosX), y = view.y(p.mPosY);
    const float a = JMASCos(p.mRotZ), b = JMASSin(p.mRotZ);
    const int reach = int((p.mWidth + p.mHeight) * .5f * scale) + 1;
    const float sx = im->width / (p.mWidth * scale), sy = im->height / (p.mHeight * scale);
    const u16 c = color(p.mColorW);
    for (int j = std::max(0, int(y) - reach); j <= std::min(side - 1, int(y) + reach); ++j)
        for (int i = std::max(0, int(x) - reach); i <= std::min(side - 1, int(x) + reach); ++i) {
            const float u = ((i + .5f - x) * a + (j + .5f - y) * b) * sx + im->width * .5f;
            const float v = ((j + .5f - y) * a - (i + .5f - x) * b) * sy + im->height * .5f;
            if (u < 0 || v < 0 || u >= im->width || v >= im->height) continue;
            const u8 texel = data[native::texelIndex(unsigned(u), (1u << im->heightLog2) - 1 - unsigned(v), 1u << im->widthLog2)];
            u16& dst = out.pixels[j * side + i];
            dst = mix565(p.field_0x58 ? 0 : dst, c, (texel >> 4) * 32 / 15);
        }
}

void point(Frame& out, int px, int py, int size, u16 c, Projection view) {
    const int x = int(view.x(px)), y = int(view.y(py));
    const int r = std::max(1, int(size * scale / 12));
    for (int j = std::max(0, y - r); j < std::min(side, y + r); ++j)
        for (int i = std::max(0, x - r); i < std::min(side, x + r); ++i)
            out.pixels[j * side + i] = c;
}
void dot(Frame& out, const dMap_2DPoint_c& p, Projection view) {
    point(out, p.field_0x14, p.field_0x16, p.field_0x1c, color(p.field_0x18), view);
}
void cursor(Frame& out, Projection view) {
    const auto& p = Map::mAgbCursor;
    const int size = p.field_0x1c / 3, delta = size / 6;
    for (int i = -1; i <= 1; ++i) {
        point(out, p.field_0x14 + i * delta, p.field_0x16, size, color(p.field_0x18), view);
        if (i) point(out, p.field_0x14, p.field_0x16 + i * delta, size, color(p.field_0x18), view);
    }
}
} // namespace

void enable(bool on) {
    enabled = on;
    if (!on) composed = nullptr;
}

bool read(Frame& out) {
    // Invalidate first. Any early exit can lead to a collision-based room
    // plan overwriting this same frame and sharing the terrain scratch.
    const bool reusable = composed == &out && out.valid;
    composed = nullptr;
    out.valid = false;
    if (!enabled || last.room < 0 || last.room != dComIfGp_roomControl_getStayNo() || dComIfGp_isEnableNextStage()) return false;
    auto* room = Map::getNowRoom();
    if (!room || room->getRoomNo() != last.room || room->getNowDspFloorNo() != last.floor ||
        !room->getStageMapInfoP() || !Map::isEnableDispMap()) return false;
    const u16 bg = color(windowColor());
    const bool rebuild = cachedRoom != last.room || cachedFloor != last.floor || cachedZoom != last.zoom ||
                         cachedBackground != bg ||
                         (last.zoom ? (cachedX != last.x || cachedZ != last.z) : cachedOverview != room->mWhole);
    if (rebuild) {
        // A failed decode cannot leave the old terrain marked reusable.
        if (cachedRoom != roomPlanCache) cachedRoom = -1;
        if (last.zoom) {
            if (!detail(*room, bg)) return false;
        } else if (!room->mWhole || !expand(*room->mWhole, bg)) return false;
        inkTerrain(bg != 0);
        cachedRoom = last.room;
        cachedFloor = last.floor;
        cachedZoom = last.zoom;
        cachedOverview = last.zoom ? nullptr : room->mWhole;
        cachedBackground = bg;
        cachedX = last.x;
        cachedZ = last.z;
    }
    out.from = 0, out.to = side;
    planned = nullptr;                     // roomPlan() no longer knows what is in the frame
    Projection view;
    if (last.zoom) memcpy(out.pixels, terrain, sizeof terrain);
    else {
        const int dx = int(std::round((last.x - room->getStageMapInfoMap0_XC()) * room->getMap0ScaleX() * scale));
        const int dy = int(std::round((last.z - room->getStageMapInfoMap0_ZC()) * room->getMap0ScaleZ() * scale));
        const bool sailing = bg && last.player && (dx || dy) && dComIfGp_checkPlayerStatus0(0, daPyStts0_SHIP_RIDE_e);
        if (!last.cursor && !last.doors && !last.chests && !last.enemies && !last.friends) {
            const auto key = overview(dx, dy, sailing);
            composed = &out;
            if (reusable && !rebuild && !out.zoom && out.coast == (bg != 0) && key == previous) {
                out.valid = true;
                return true;
            }
            previous = key;
        }
        if (sailing) view = offshore(out,dx,dy);
        else whole(out, dx, dy, bg);
    }
    const bool front = last.cursor && Map::agbFlashCheck();
    if (last.cursor && !front) cursor(out,view);
    if (last.restart) triangle(out, Map::mPointRestart,view);
    for (int i = 0; i < last.doors; ++i) icon(out, Map::mDoor[i],view);
    for (int i = 0; i < last.chests; ++i) icon(out, Map::mTbox[i],view);
    if (last.ship) icon(out, Map::mShip,view);
    for (int i = 0; i < last.enemies; ++i) dot(out, Map::mPoint[i],view);
    for (int i = 0; i < last.friends; ++i) dot(out, Map::mPointFriend[i],view);
    if (last.player) triangle(out, Map::mCursor,view);
    if (front) cursor(out,view);
    out.coast = bg != 0;
    out.zoom = last.zoom;
    out.valid = true;
    return false;
}
} // namespace minimap
