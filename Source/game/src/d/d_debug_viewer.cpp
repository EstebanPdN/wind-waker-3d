//
// Shapes for looking at what the game calculates with: bodies of collisions, planes, directions. The retail game never
// calls them. The names are those of the debug builds; how it is drawn is our own: the triangles of a step are collected
// and go out in one draw for each of the two draw buffers, once for what the scene hides and once for what it does not.
//

#include "d/dolzel.h" // IWYU pragma: keep

#include "d/d_debug_viewer.h"
#include "d/d_debug_pad.h"
#include "d/d_com_inf_game.h"
#include "f_ap/f_ap_game.h"
#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "JSystem/J3DGraphBase/J3DPacket.h"
#include "JSystem/JUtility/JUTDbPrint.h"
#include "JSystem/JUtility/JUTReport.h"
#include "render/hand.hpp"
#include "stdio.h"

struct dDbVw_corner {
    cXyz place;
    GXColor color;
};

class dDbVw_packet : public J3DPacket {
public:
    virtual void draw();

    dDbVw_corner* mCorners;
    u32 mCount;
    u32 mStep;
    bool mHidden; // By the scene
};

static const u32 l_mostCorners = 3 * 2048;
static dDbVw_packet l_packet[2][2]; // [draw buffer][hidden by the scene]

void dDbVw_packet::draw() {
    using namespace render::hand;
    static constexpr native::Look l_look = look({{keep(Raster), keep(Raster)}});
    static constexpr render::Surface l_surface[2] = {surface(l_look, pixels(Over, NoDepth)), surface(l_look, pixels(Over, DepthWritten))};

    render::PlainVertex* v = render::vertices<render::PlainVertex>(mCount);
    if (v == NULL) {
        return;
    }
    const float (&o)[3] = render::origin();
    for (u32 i = 0; i < mCount; i++) {
        const dDbVw_corner& c = mCorners[i];
        v[i] = {c.place.x - o[0], c.place.y - o[1], c.place.z - o[2], {c.color.r, c.color.g, c.color.b, c.color.a}};
    }
    render::batch(&l_surface[mHidden], render::world(), render::Primitive::Triangles, v, mCount);
}

static void triangle(int i_bufferType, const cXyz& i_a, const cXyz& i_b, const cXyz& i_c, const GXColor& i_color, u8 i_clipZ) {
    dDbVw_packet& packet = l_packet[i_bufferType == J3DSysDrawBuf_Xlu][i_clipZ != 0];
    if (packet.mCorners == NULL) {
        packet.mCorners = new (JKRGetSystemHeap(), 4) dDbVw_corner[l_mostCorners];
        packet.mHidden = i_clipZ != 0;
        if (packet.mCorners == NULL) {
            return;
        }
    }
    if (packet.mCount == 0 || packet.mStep != render::step()) {
        packet.mCount = 0;
        packet.mStep = render::step();
        j3dSys.getDrawBuffer(i_bufferType)->entryImm(&packet, 0);
    }
    if (packet.mCount + 3 > l_mostCorners) {
        return;
    }
    dDbVw_corner* c = &packet.mCorners[packet.mCount];
    c[0].place = i_a;
    c[1].place = i_b;
    c[2].place = i_c;
    c[0].color = c[1].color = c[2].color = i_color;
    packet.mCount += 3;
}

static void quad4(int i_bufferType, const cXyz& i_a, const cXyz& i_b, const cXyz& i_c, const cXyz& i_d, const GXColor& i_color, u8 i_clipZ) {
    triangle(i_bufferType, i_a, i_b, i_c, i_color, i_clipZ);
    triangle(i_bufferType, i_a, i_c, i_d, i_color, i_clipZ);
}

// The same colour, darker where a face looks down.
static GXColor shade(const GXColor& i_color, f32 i_up) {
    const f32 light = 0.7f + 0.3f * i_up;
    GXColor color = {(u8)(i_color.r * light), (u8)(i_color.g * light), (u8)(i_color.b * light), i_color.a};
    return color;
}

void dDbVw_drawCube8p(int i_bufferType, cXyz* i_points, const GXColor& i_color) {
    static const u8 l_side[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 2, 6, 4}, {1, 5, 7, 3}, {2, 3, 7, 6}, {0, 4, 5, 1}};
    static const f32 l_up[6] = {1.0f, -1.0f, 0.0f, 0.0f, 0.3f, -0.3f};
    for (int i = 0; i < 6; i++) {
        const u8* s = l_side[i];
        quad4(i_bufferType, i_points[s[0]], i_points[s[1]], i_points[s[2]], i_points[s[3]], shade(i_color, l_up[i]), TRUE);
    }
}

void dDbVw_drawCube(int i_bufferType, cXyz& i_pos, cXyz& i_size, csXyz& i_angle, const GXColor& i_color) {
    mDoMtx_stack_c::transS(i_pos);
    mDoMtx_stack_c::XYZrotM(i_angle.x, i_angle.y, i_angle.z);
    cXyz points[8];
    for (int i = 0; i < 8; i++) {
        points[i].set(i & 1 ? i_size.x : -i_size.x, i & 4 ? -i_size.y : i_size.y, i & 2 ? i_size.z : -i_size.z);
        mDoMtx_stack_c::multVec(&points[i], &points[i]);
    }
    dDbVw_drawCube8p(i_bufferType, points, i_color);
}

void dDbVw_drawTriangle(int i_bufferType, cXyz* i_points, const GXColor& i_color, u8 i_clipZ) {
    triangle(i_bufferType, i_points[0], i_points[1], i_points[2], i_color, i_clipZ);
}

void dDbVw_drawQuad(int i_bufferType, cXyz* i_points, const GXColor& i_color, u8 i_clipZ) {
    quad4(i_bufferType, i_points[0], i_points[1], i_points[2], i_points[3], i_color, i_clipZ);
}

void dDbVw_drawQuad(int i_bufferType, cXyz* param_1, cXyz* param_2, cXyz* i_pos, s16 i_rotY, const GXColor& i_color, u8 i_clipZ) {
    cXyz points[4];

    points[0] = *param_1;
    points[2] = *param_2;

    points[1].x = param_2->x;
    points[1].y = param_1->y;
    points[1].z = param_1->z;

    points[3].x = param_1->x;
    points[3].y = param_1->y;
    points[3].z = param_2->z;

    mDoMtx_stack_c::transS(*i_pos);
    mDoMtx_stack_c::YrotM(i_rotY);

    for (int i = 0; i < 4; i++) {
        mDoMtx_stack_c::multVec(&points[i], &points[i]);
    }

    dDbVw_drawQuad(i_bufferType, points, i_color, i_clipZ);
}

// Two crossed bands, i_width in sixths of a GameCube pixel at 1000 units from the eye.
void dDbVw_drawLine(int i_bufferType, cXyz& i_start, cXyz& i_end, const GXColor& i_color, u8 i_clipZ, u8 i_width) {
    cXyz way = i_end - i_start;
    if (way.abs2() == 0.0f) {
        return;
    }
    way.normalize();
    const f32 width = i_width * 0.15f;
    cXyz side = std::fabs(way.y) < 0.9f ? cXyz(way.z, 0.0f, -way.x) : cXyz(0.0f, way.z, -way.y);
    side.normalize();
    cXyz other = way.outprod(side);
    side *= width;
    other *= width;
    quad4(i_bufferType, i_start - side, i_start + side, i_end + side, i_end - side, i_color, i_clipZ);
    quad4(i_bufferType, i_start - other, i_start + other, i_end + other, i_end - other, i_color, i_clipZ);
}

void dDbVw_drawArrow(int i_bufferType, cXyz& i_pos, cXyz& param_2, const GXColor& i_color, u8 i_clipZ, u8 i_width) {
    dDbVw_drawLine(i_bufferType, i_pos, param_2, i_color, i_clipZ, i_width);
    const cXyz way = param_2 - i_pos;
    const f32 length = way.abs();
    mDoMtx_stack_c::transS(i_pos);
    mDoMtx_stack_c::YrotM(way.atan2sX_Z());
    mDoMtx_stack_c::XrotM(cM_atan2s(JMAFastSqrt(SQUARE(way.x) + SQUARE(way.z)), way.y));
    cXyz corners[4];
    for (int i = 0; i < 4; i++) {
        corners[i].set(i == 1 ? length * 0.1f : i == 3 ? length * -0.1f : 0.0f, length * 0.8f, i == 0 ? length * 0.1f : i == 2 ? length * -0.1f : 0.0f);
        mDoMtx_stack_c::multVec(&corners[i], &corners[i]);
    }
    for (int i = 0; i < 4; i++) {
        triangle(i_bufferType, param_2, corners[i], corners[(i + 1) & 3], i_color, i_clipZ);
    }
}

void dDbVw_drawPoint(int i_bufferType, cXyz& i_pos, const GXColor& i_color, u8 i_clipZ, u8 i_width) {
    const f32 size = i_width * 0.15f;
    for (int i = 0; i < 3; i++) {
        cXyz a(0.0f, 0.0f, 0.0f), b(0.0f, 0.0f, 0.0f);
        (&a.x)[i] = size;
        (&b.x)[(i + 1) % 3] = size;
        quad4(i_bufferType, i_pos - a, i_pos - b, i_pos + a, i_pos + b, i_color, i_clipZ);
    }
}

void dDbVw_drawCircle(int i_bufferType, cXyz& i_pos, f32 i_radius, const GXColor& i_color, u8 i_clipZ, u8 i_width) {
    const int numEdges = 36;
    cXyz last = i_pos;
    last.x += i_radius;
    for (int i = 1; i <= numEdges; i++) {
        const s16 angle = i * 0x10000 / numEdges;
        cXyz next(i_pos.x + cM_scos(angle) * i_radius, i_pos.y, i_pos.z + cM_ssin(angle) * i_radius);
        dDbVw_drawLine(i_bufferType, last, next, i_color, i_clipZ, i_width);
        last = next;
    }
}

// A body of revolution in the matrix's space, from ring to ring; the rings are (radius, height).
static void lathe(int i_bufferType, const Mtx i_mtx, const f32 (*i_ring)[2], int i_rings, const GXColor& i_color, u8 i_clipZ) {
    const int sides = 12;
    for (int r = 0; r + 1 < i_rings; r++) {
        const f32 up = (i_ring[r][0] - i_ring[r + 1][0]) * (i_ring[r + 1][1] >= i_ring[r][1] ? 1.0f : -1.0f);
        const GXColor color = shade(i_color, up);
        for (int s = 0; s < sides; s++) {
            cXyz p[4];
            for (int k = 0; k < 4; k++) {
                const f32* ring = i_ring[r + (k >> 1)];
                const s16 angle = (s + ((k >> 1) ^ (k & 1))) * 0x10000 / sides;
                p[k].set(cM_ssin(angle) * ring[0], ring[1], cM_scos(angle) * ring[0]);
                cMtx_multVec(i_mtx, &p[k], &p[k]);
            }
            quad4(i_bufferType, p[0], p[1], p[2], p[3], color, i_clipZ);
        }
    }
}

void dDbVw_drawSphere(int i_bufferType, cXyz& i_pos, f32 i_size, const GXColor& i_color, u8 i_clipZ) {
    static const f32 l_ring[7][2] = {{0.0f, -1.0f}, {0.5f, -0.866f}, {0.866f, -0.5f}, {1.0f, 0.0f}, {0.866f, 0.5f}, {0.5f, 0.866f}, {0.0f, 1.0f}};
    mDoMtx_stack_c::transS(i_pos);
    mDoMtx_stack_c::scaleM(i_size, i_size, i_size);
    lathe(i_bufferType, mDoMtx_stack_c::get(), l_ring, 7, i_color, i_clipZ);
}

static const f32 l_cylinder[4][2] = {{0.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};

void dDbVw_drawCylinder(int i_bufferType, cXyz& i_pos, f32 i_radius, f32 i_height, const GXColor& i_color, u8 i_clipZ) {
    mDoMtx_stack_c::transS(i_pos.x, i_pos.y + i_height * 0.5f, i_pos.z);
    mDoMtx_stack_c::scaleM(i_radius, i_height * 0.5f, i_radius);
    lathe(i_bufferType, mDoMtx_stack_c::get(), l_cylinder, 4, i_color, i_clipZ);
}

// Its axis is the matrix's z.
void dDbVw_drawCylinderM(int i_bufferType, Mtx i_mtx, const GXColor& i_color, u8 i_clipZ) {
    mDoMtx_stack_c::copy(i_mtx);
    mDoMtx_stack_c::XrotM(-0x4000);
    lathe(i_bufferType, mDoMtx_stack_c::get(), l_cylinder, 4, i_color, i_clipZ);
}

static bool reportOK() {
    return !dComIfG_isDebugMode() && !dDebugPad.Active();
}

static JUtility::TColor ShadowDarkColor(0, 0, 0, 0x80);
static JUtility::TColor ShadowLightColor(0xFF, 0xFF, 0xFF, 0x80);

int dDbVw_Report(int x, int y, char const* string, ...) {
    UNUSED(string);
    char buffer[256];

    if (reportOK()) {
        va_list list;
        va_start(list, string);
        vsnprintf(buffer, sizeof(buffer), string, list);
        va_end(list);
    
        JUTDbPrint::getManager()->flush();

        if (g_HIO.mColor & 0xF0F0F000) {
            JUTDbPrint::getManager()->setCharColor(ShadowDarkColor);
        } else {
            JUTDbPrint::getManager()->setCharColor(ShadowLightColor);
        }

        JUTReport(x + 2, y + 2, buffer);
        JUTDbPrint::getManager()->flush();
    
        JUTDbPrint::getManager()->setCharColor(g_HIO.mColor);
        JUTReport(x, y, buffer);
        JUTDbPrint::getManager()->flush();
        return 1;
    }

    return 0;
}
