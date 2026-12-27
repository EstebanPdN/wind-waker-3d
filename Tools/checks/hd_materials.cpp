// Host checks for room light, constant-colour water and threshold masks.
// clang++ -std=c++20 -ISource/port/include -ISource/render/include Tools/checks/hd_materials.cpp
#include "port/painted_light.hpp"
#include "render/alpha_mask.hpp"
#include "render/room_normals.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>

using namespace native;

int main() {
    {
        // A clockwise floor with one unused vertex. The stream supplies
        // matrix zero for every corner, including degenerate geometry.
        using namespace render::room;
        struct Data {
            Vector positions[5];
            std::uint16_t triangles[9];
        } data{{{0,0,0},{1,0,0},{1,0,1},{0,0,1},{2,1,0}}, {0,1,2,0,2,3,4,4,4}};
        Shape floor{};
        floor.flags = ShapeColor;
        floor.stride = sizeof(Vector);
        floor.vertexCount = 5;
        floor.groupCount = 1;
        floor.indexCount = 9;
        floor.indices = offsetof(Data, triangles);
        Vector scratch[5];
        Normal out[5];
        const auto* base = reinterpret_cast<const std::uint8_t*>(&data);
        assert(normals(base, floor, scratch, out));
        for (unsigned i = 0; i < 5; ++i) {
            assert(out[i].x == 0 && out[i].z == 0 && out[i].matrix == 0);
            assert(out[i].y == (i < 4 ? kNormalOne : 0));
        }
        data.triangles[8] = 5;
        assert(!normals(base, floor, scratch, out));
        floor.flags |= ShapeNormal;
        assert(!needsNormals(floor));
        floor.flags = ShapeColor | ShapeSkin;
        assert(!needsNormals(floor));
    }
    // Recolour two vertices with different alphas and padding. A geometry
    // match alone cannot authorize a patch for a different original colour.
    Shape shape{};
    shape.stride = 8;
    shape.vertexCount = 2;
    shape.flags = ShapeColor;
    std::array<std::uint8_t, 16> bytes{9, 8, 7, 6, 1, 2, 3, 65, 7, 6, 5, 4, 4, 5, 6, 128};
    const auto original = bytes;
    std::uint32_t check = 2166136261u;
    for (unsigned c = 1; c <= 6; ++c) check = (check ^ c) * 16777619u;
    std::uint8_t key[4];
    for (unsigned c = 0; c < 4; ++c) key[c] = std::uint8_t(check >> (8 * c));
    assert(hd::matchesLight(bytes.data(), &shape, 1, 2, key));
    assert(!hd::matchesLight(bytes.data(), &shape, 1, 1, key));
    assert(!hd::matchesLight(bytes.data(), &shape, 1, 3, key));
    constexpr std::uint8_t patch[]{255, 16, 32, 64, 128, 3};
    for (auto parts : {1u, 3u}) {
        hd::toggleLight(bytes.data(), shape, patch, parts);
        assert(bytes[4] == 254 && bytes[12] == (4 ^ patch[parts]));
        assert(bytes[7] == 65 && bytes[15] == 128);
        assert(!hd::matchesLight(bytes.data(), &shape, 1, 2, key));
        hd::toggleLight(bytes.data(), shape, patch, parts);
        assert(bytes == original);
    }
    Look l{};
    for (unsigned i = 0; i < 3; ++i) {
        l.low[i] = P_Color + i;
        l.high[i] = P_Konst + i;
        l.select[i] = i;
    }
    assert(hd::paintedMix(l, ShapeColor));
    assert(!hd::paintedMix(l, ShapeTexture0));
    l.select[0] = 3;
    assert(!hd::paintedMix(l, ShapeColor));
    l.select[0] = 0;
    for (unsigned i = 0; i < 3; ++i) l.high[i] = l.low[i];
    assert(!hd::paintedMix(l, ShapeColor)); // constant C0
    for (unsigned i = 0; i < 3; ++i) {
        l.bufferColor[i] = l.low[i];
        l.low[i] = l.high[i] = 0;
    }
    assert(!hd::paintedMix(l, ShapeColor)); // buffered C0

    Look mask{};
    mask.stageCount = 4;
    mask.stage[0] = {0x0e43000e, 0, 0x90000, 0, {0, 0, 0, P_Color + 7}};
    mask.stage[1] = {0x005f00ef, 0x22, 0x10005, 2, {0, 0, 0, P_Color + 11}};
    mask.stage[2] = {0x00ff004e, 0x22000, 0x20001, 0x20000, {}};
    mask.stage[3] = {0x00fd0f3e, 0, 0x10008, 0, {}};
    Registers r{};
    r.color[2][3] = 12;
    for (int a = 0; a < 256; ++a) {
        r.color[1][3] = a;
        assert(emptyAlphaMask(mask, r) == (a <= 12));
        if (!emptyAlphaMask(mask, r)) continue;
        for (int sum = 0; sum <= 510; ++sum) {
            int first = std::min(255, sum) * a / 255;
            int red = std::max(0, first - r.color[2][3]) * 4;
            assert(red == 0);
        }
    }
    r.color[1][3] = 8;
    mask.stage[0].scale = 1 << 16;
    assert(!emptyAlphaMask(mask, r));
    mask.stage[0].scale = 0;
    mask.stage[3].operand |= 1 << 16;
    assert(!emptyAlphaMask(mask, r)); // inverted alpha
    std::puts("HD material checks passed");
}
