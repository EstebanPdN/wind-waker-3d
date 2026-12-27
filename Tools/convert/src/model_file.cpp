#include "model_file.hpp"
#include "image.hpp"

namespace ww::convert {
namespace {

Vec3 vec(View v, std::size_t o) { return {v.f32(o), v.f32(o + 4), v.f32(o + 8)}; }
Color8 color8(View v, std::size_t o) { return {v.u8(o), v.u8(o + 1), v.u8(o + 2), v.u8(o + 3)}; }

std::vector<std::string> nameTable(View v) {
    std::vector<std::string> names;
    const std::uint16_t count = v.u16(0);
    for (std::uint16_t i = 0; i < count; ++i) names.push_back(v.text(v.u16(4 + i * 4 + 2)));
    return names;
}

void readInformation(Model& m, View b) {
    m.flags = b.u16(8);
    for (std::size_t o = b.u32(0x14);; o += 4) {
        const Node n{b.u16(o), b.u16(o + 2)};
        m.nodes.push_back(n);
        if (n.type == 0) break;
    }
}

void readVertices(Model& m, View b) {
    for (std::size_t o = b.u32(8);; o += 16) {
        const VertexFormat f{b.u32(o), b.u32(o + 4), b.u32(o + 8), b.u8(o + 12)};
        if (f.attribute == src::NoAttribute) break;
        m.formats.push_back(f);
    }
    for (std::size_t i = 0; i < 13; ++i) {
        const std::uint32_t start = b.u32(0x0C + i * 4);
        if (!start) continue;
        std::uint32_t end = std::uint32_t(b.size); // The arrays follow each other; the next offset ends this one.
        for (std::size_t j = 0; j < 13; ++j) {
            const std::uint32_t other = b.u32(0x0C + j * 4);
            if (other > start && other < end) end = other;
        }
        m.arrays[i] = b.sub(start, end - start);
    }
}

void readEnvelopes(Model& m, View b) {
    const std::uint16_t count = b.u16(8);
    if (!count) return;
    const std::size_t sizes = b.u32(0x0C), indices = b.u32(0x10), weights = b.u32(0x14);
    std::size_t at = 0;
    for (std::uint16_t i = 0; i < count; ++i) {
        Envelope e;
        for (std::uint8_t n = b.u8(sizes + i); n; --n, ++at) {
            e.joints.push_back(b.u16(indices + at * 2));
            e.weights.push_back(b.f32(weights + at * 4));
        }
        m.envelopes.push_back(std::move(e));
    }
    const std::size_t inverse = b.u32(0x18);
    for (std::size_t o = inverse; inverse && o + 48 <= b.size; o += 48) {
        std::array<float, 12> a{};
        for (std::size_t i = 0; i < 12; ++i) a[i] = b.f32(o + i * 4);
        m.inverseBind.push_back(a);
    }
}

void readDrawMatrices(Model& m, View b) {
    const std::uint16_t count = b.u16(8);
    const std::size_t flags = b.u32(0x0C), indices = b.u32(0x10);
    for (std::uint16_t i = 0; i < count; ++i) m.drawMatrices.push_back({b.u8(flags + i) != 0, b.u16(indices + i * 2)});
}

void readJoints(Model& m, View b) {
    const std::uint16_t count = b.u16(8);
    const std::size_t data = b.u32(0x0C), index = b.u32(0x10);
    const auto names = b.u32(0x14) ? nameTable(b.from(b.u32(0x14))) : std::vector<std::string>{};
    for (std::uint16_t i = 0; i < count; ++i) {
        const std::size_t o = data + std::size_t(b.u16(index + i * 2)) * 0x40;
        Joint j;
        j.name = i < names.size() ? names[i] : "";
        j.kind = b.u16(o);
        j.noParentScale = b.u8(o + 2);
        j.scale = vec(b, o + 4);
        for (int k = 0; k < 3; ++k) j.rotation[std::size_t(k)] = b.s16(o + 0x10 + std::size_t(k) * 2);
        j.translation = vec(b, o + 0x18);
        j.radius = b.f32(o + 0x24);
        j.low = vec(b, o + 0x28);
        j.high = vec(b, o + 0x34);
        m.joints.push_back(std::move(j));
    }
}

void readShapes(Model& m, View b) {
    const std::uint16_t count = b.u16(8);
    const std::size_t init = b.u32(0x0C), index = b.u32(0x10), uses = b.u32(0x18), matrixTable = b.u32(0x1C),
                      lists = b.u32(0x20), matrixInit = b.u32(0x24), drawInit = b.u32(0x28);
    for (std::uint16_t i = 0; i < count; ++i) {
        const std::size_t o = init + std::size_t(b.u16(index + i * 2)) * 0x28;
        Shape s;
        s.matrixKind = b.u8(o);
        const std::uint16_t packets = b.u16(o + 2), firstUse = b.u16(o + 4), firstMatrix = b.u16(o + 6), firstDraw = b.u16(o + 8);
        s.radius = b.f32(o + 0x0C);
        s.low = vec(b, o + 0x10);
        s.high = vec(b, o + 0x1C);
        for (std::size_t u = uses + firstUse;; u += 8) {
            const VertexUse use{b.u32(u), b.u32(u + 4)};
            if (use.attribute == src::NoAttribute) break;
            if (use.attribute > 20 && use.attribute != src::NormalTangents) throw FormatError("unknown vertex attribute " + std::to_string(use.attribute));
            s.uses.push_back(use);
        }
        for (std::uint16_t p = 0; p < packets; ++p) {
            Packet packet;
            const std::size_t mi = matrixInit + std::size_t(firstMatrix + p) * 8;
            const std::uint16_t used = b.u16(mi), usedCount = b.u16(mi + 2);
            const std::uint32_t firstUsed = b.u32(mi + 4);
            if (s.matrixKind == 3)
                for (std::uint16_t k = 0; k < usedCount; ++k) packet.matrices.push_back(b.u16(matrixTable + (std::size_t(firstUsed) + k) * 2));
            else
                packet.matrices.push_back(used);
            const std::size_t di = drawInit + std::size_t(firstDraw + p) * 8;
            const View list = b.sub(lists + b.u32(di + 4), b.u32(di));
            std::size_t at = 0;
            while (at < list.size) {
                const std::uint8_t op = list.u8(at++);
                if (op == 0) continue; // Padding
                if ((op & 0x80) == 0) throw FormatError("a shape's list holds something else than primitives");
                const std::uint16_t corners = list.u16(at);
                at += 2;
                packet.primitives.push_back({std::uint8_t(op & 0xF8), std::uint32_t(packet.corners.size()), corners});
                for (std::uint16_t c = 0; c < corners; ++c) {
                    Corner corner;
                    for (const VertexUse& use : s.uses) {
                        std::uint16_t value = 0;
                        switch (use.kind) {
                        case src::None: continue;
                        case src::Direct:
                            if (use.attribute > 8) throw FormatError("a shape holds vertex values in its list");
                            value = list.u8(at++);
                            break;
                        case src::Index8: value = list.u8(at++); break;
                        case src::Index16: value = list.u16(at); at += 2; break;
                        default: throw FormatError("unknown index kind");
                        }
                        corner.index[use.attribute == src::NormalTangents ? std::size_t(src::Normal) : use.attribute] = value;
                    }
                    packet.corners.push_back(corner);
                }
            }
            s.packets.push_back(std::move(packet));
        }
        m.shapes.push_back(std::move(s));
    }
}

// Where the two versions of the material block keep their tables (offsets in the block's head) and what a material's
// record says (offsets in the record). The older one has no ambient colours, no lights and no bent coordinates.
struct MaterialLayout {
    std::size_t cull, matColor, chanCount, chan, genCount, gen, matrix, texNo, order, reg, konst, stageCount, stage, swap, swapTable, fog, alpha, blend, depth, early, dither;
    std::size_t size, rGen, rMatrix, rTexNo, rKonst, rKonstColor, rKonstAlpha, rOrder, rReg, rStage, rSwap, rSwapTable, rFog, rAlpha, rBlend;
    bool older;
};
constexpr MaterialLayout kMat3{0x1C, 0x20, 0x24, 0x28, 0x34, 0x38, 0x40, 0x48, 0x4C, 0x50, 0x54, 0x58, 0x5C, 0x60, 0x64, 0x68, 0x6C, 0x70, 0x74, 0x78, 0x7C,
                               0x14C, 0x28, 0x48, 0x84, 0x94, 0x9C, 0xAC, 0xBC, 0xDC, 0xE4, 0x104, 0x124, 0x144, 0x146, 0x148, false};
constexpr MaterialLayout kMat2{0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x34, 0x3C, 0x40, 0x44, 0x48, 0x4C, 0x50, 0x54, 0x58, 0x5C, 0x60, 0x64, 0x68, 0x6C, 0x70,
                               0x138, 0x14, 0x34, 0x70, 0x80, 0x88, 0x98, 0xA8, 0xC8, 0xD0, 0xF0, 0x110, 0x130, 0x132, 0x134, true};

void readMaterials(Model& m, View b, const MaterialLayout& l) {
    const std::uint16_t count = b.u16(8);
    const auto at = [&](std::size_t field) { return std::size_t(b.u32(field)); };
    const std::size_t init = at(0x0C), ids = at(0x10), nameAt = at(0x14), indirectAt = l.older ? 0 : at(0x18), cull = at(l.cull),
                      matColor = at(l.matColor), chanCount = at(l.chanCount), chan = at(l.chan), ambColor = l.older ? 0 : at(0x2C), genCount = at(l.genCount),
                      gen = at(l.gen), matrix = at(l.matrix), texNo = at(l.texNo), order = at(l.order), reg = at(l.reg), konst = at(l.konst),
                      stageCount = at(l.stageCount), stage = at(l.stage), swap = at(l.swap), swapTable = at(l.swapTable), fog = at(l.fog),
                      alpha = at(l.alpha), blend = at(l.blend), depth = at(l.depth), early = at(l.early), dither = at(l.dither);
    const auto names = nameAt ? nameTable(b.from(nameAt)) : std::vector<std::string>{};
    const bool hasIndirect = indirectAt && indirectAt > nameAt + 4;
    for (std::uint16_t i = 0; i < count; ++i) {
        Material t;
        t.name = i < names.size() ? names[i] : "";
        t.source = b.u16(ids + i * 2);
        const View d = b.sub(init + std::size_t(t.source) * l.size, l.size);
        const auto index8 = [&](std::size_t field, std::size_t table, std::uint8_t none) {
            const std::uint8_t n = d.u8(field);
            return n == 0xFF ? none : b.u8(table + n);
        };
        t.mode = d.u8(0);
        if (d.u8(1) != 0xFF) t.cull = std::uint8_t(b.u32(cull + std::size_t(d.u8(1)) * 4));
        else t.cull = 0xFF;
        t.channelCount = index8(2, chanCount, 0);
        const std::uint8_t gens = index8(3, genCount, 0);
        const std::uint8_t stages = index8(4, stageCount, 0xFF);
        t.depthBeforeTexture = index8(5, early, 0) != 0;
        t.dither = index8(7, dither, 1) != 0;
        if (d.u8(6) != 0xFF) {
            const std::size_t z = depth + std::size_t(d.u8(6)) * 4;
            t.depth = {b.u8(z), b.u8(z + 1), b.u8(z + 2)};
        } else {
            t.depth = {1, 3, 1};
        }
        for (std::size_t k = 0; k < 2; ++k) {
            const std::uint16_t c = d.u16(8 + k * 2), a = l.older ? 0xFFFF : d.u16(0x14 + k * 2);
            t.materialColor[k] = c == 0xFFFF ? Color8{255, 255, 255, 255} : color8(b, matColor + std::size_t(c) * 4);
            t.ambientColor[k] = a == 0xFFFF ? Color8{0x32, 0x32, 0x32, 0x32} : color8(b, ambColor + std::size_t(a) * 4);
        }
        for (std::size_t k = 0; k < 4; ++k) {
            const std::uint16_t n = d.u16(0x0C + k * 2);
            if (n == 0xFFFF) { t.channel[k] = {0, 0, 0, 2, 2, 0}; continue; }
            const std::size_t o = chan + std::size_t(n) * 8;
            t.channel[k] = {b.u8(o), b.u8(o + 1), b.u8(o + 2), b.u8(o + 3), b.u8(o + 4), b.u8(o + 5)};
        }
        for (std::size_t k = 0; k < gens; ++k) {
            const std::uint16_t n = d.u16(l.rGen + k * 2);
            if (n == 0xFFFF) { t.coordinates.push_back({1, std::uint8_t(4 + k), 60}); continue; }
            const std::size_t o = gen + std::size_t(n) * 4;
            t.coordinates.push_back({b.u8(o), b.u8(o + 1), b.u8(o + 2)});
        }
        for (std::size_t k = 0; k < 8; ++k) {
            const std::uint16_t n = d.u16(l.rMatrix + k * 2);
            if (n != 0xFFFF) {
                const std::size_t o = matrix + std::size_t(n) * 0x64;
                TextureMatrix x;
                x.projection = b.u8(o);
                x.info = b.u8(o + 1);
                x.center = vec(b, o + 4);
                x.scaleS = b.f32(o + 0x10);
                x.scaleT = b.f32(o + 0x14);
                x.rotation = b.s16(o + 0x18);
                x.translationS = b.f32(o + 0x1C);
                x.translationT = b.f32(o + 0x20);
                for (std::size_t r = 0; r < 4; ++r)
                    for (std::size_t c = 0; c < 4; ++c) x.effect[r][c] = b.f32(o + 0x24 + (r * 4 + c) * 4);
                t.matrices[k] = x;
            }
            const std::uint16_t image = d.u16(l.rTexNo + k * 2);
            t.images[k] = image == 0xFFFF ? 0xFFFF : b.u16(texNo + std::size_t(image) * 2);
        }
        for (std::size_t k = 0; k < 4; ++k) {
            const std::uint16_t kc = d.u16(l.rKonst + k * 2), rc = d.u16(l.rReg + k * 2), st = d.u16(l.rSwapTable + k * 2);
            t.konst[k] = kc == 0xFFFF ? Color8{255, 255, 255, 255} : color8(b, konst + std::size_t(kc) * 4);
            if (rc != 0xFFFF) {
                const std::size_t o = reg + std::size_t(rc) * 8;
                t.registers[k] = {b.s16(o), b.s16(o + 2), b.s16(o + 4), b.s16(o + 6)};
            }
            t.swapTable[k] = {0, 1, 2, 3};
            if (st != 0xFFFF)
                for (std::size_t c = 0; c < 4; ++c) t.swapTable[k][c] = b.u8(swapTable + std::size_t(st) * 4 + c);
        }
        for (std::size_t k = 0; k < stages && stages != 0xFF; ++k) {
            const std::uint16_t on = d.u16(l.rOrder + k * 2), sn = d.u16(l.rStage + k * 2), wn = d.u16(l.rSwap + k * 2);
            Order o;
            if (on != 0xFFFF) o = {b.u8(order + std::size_t(on) * 4), b.u8(order + std::size_t(on) * 4 + 1), b.u8(order + std::size_t(on) * 4 + 2)};
            t.orders.push_back(o);
            Stage s;
            s.color = {10, 15, 15, 0}, s.colorClamp = 1; // The light colour alone, unless the file says otherwise
            s.alpha = {5, 7, 7, 0}, s.alphaClamp = 1;
            if (sn != 0xFFFF) {
                const std::size_t p = stage + std::size_t(sn) * 0x14;
                for (std::size_t c = 0; c < 4; ++c) {
                    s.color[c] = b.u8(p + 1 + c);
                    s.alpha[c] = b.u8(p + 10 + c);
                }
                s.colorOp = b.u8(p + 5); s.colorBias = b.u8(p + 6); s.colorScale = b.u8(p + 7); s.colorClamp = b.u8(p + 8); s.colorOut = b.u8(p + 9);
                s.alphaOp = b.u8(p + 14); s.alphaBias = b.u8(p + 15); s.alphaScale = b.u8(p + 16); s.alphaClamp = b.u8(p + 17); s.alphaOut = b.u8(p + 18);
            }
            t.stages.push_back(s);
            Swap w;
            if (wn != 0xFFFF) w = {b.u8(swap + std::size_t(wn) * 4), b.u8(swap + std::size_t(wn) * 4 + 1)};
            t.swaps.push_back(w);
            const std::uint8_t kc = d.u8(l.rKonstColor + k), ka = d.u8(l.rKonstAlpha + k);
            t.konstColor.push_back(kc == 0xFF ? 0x0C : kc);
            t.konstAlpha.push_back(ka == 0xFF ? 0x1C : ka);
        }
        const std::uint16_t fogNo = d.u16(l.rFog), alphaNo = d.u16(l.rAlpha), blendNo = d.u16(l.rBlend);
        if (fogNo != 0xFFFF) {
            const std::size_t o = fog + std::size_t(fogNo) * 0x2C;
            t.fog = {b.u8(o), b.u8(o + 1), b.u16(o + 2), b.f32(o + 4), b.f32(o + 8), b.f32(o + 12), b.f32(o + 16), color8(b, o + 20)};
        }
        if (alphaNo != 0xFFFF) {
            const std::size_t o = alpha + std::size_t(alphaNo) * 8;
            t.alphaTest = {b.u8(o), b.u8(o + 1), b.u8(o + 2), b.u8(o + 3), b.u8(o + 4)};
        } else {
            t.alphaTest = {7, 0, 0, 7, 0};
        }
        if (blendNo != 0xFFFF) {
            const std::size_t o = blend + std::size_t(blendNo) * 4;
            t.blend = {b.u8(o), b.u8(o + 1), b.u8(o + 2), b.u8(o + 3)};
        } else {
            t.blend = {1, 4, 5, 5};
        }
        if (hasIndirect) {
            const View x = b.sub(indirectAt + std::size_t(i) * 0x138, 0x138);
            t.indirect.enabled = x.u8(0) == 1;
            t.indirect.stages = t.indirect.enabled ? x.u8(1) : 0;
            for (std::size_t k = 0; k < 3; ++k) {
                t.indirect.order[k] = {x.u8(4 + k * 4), x.u8(5 + k * 4)};
                for (std::size_t c = 0; c < 6; ++c) t.indirect.matrix[k].value[c] = x.f32(0x14 + k * 0x1C + c * 4);
                t.indirect.matrix[k].exponent = x.s8(0x14 + k * 0x1C + 0x18);
                t.indirect.scale[k] = {x.u8(0x68 + k * 4), x.u8(0x69 + k * 4)};
            }
            for (std::size_t k = 0; k < 16; ++k) {
                const std::size_t o = 0x78 + k * 12;
                t.indirect.use[k] = {x.u8(o), x.u8(o + 1), x.u8(o + 2), x.u8(o + 3), x.u8(o + 4), x.u8(o + 5), x.u8(o + 6), x.u8(o + 7), x.u8(o + 8)};
            }
        }
        m.materials.push_back(std::move(t));
    }
}

void readImages(Model& m, View b) {
    const std::uint16_t count = b.u16(8);
    const std::size_t headers = b.u32(0x0C);
    const auto names = b.u32(0x10) ? nameTable(b.from(b.u32(0x10))) : std::vector<std::string>{};
    for (std::uint16_t i = 0; i < count; ++i)
        m.images.push_back(readImage(b, headers + std::size_t(i) * 0x20, i < names.size() ? names[i] : ""));
}

void readLists(Model& m, View b) {
    const std::uint16_t count = b.u16(8);
    const std::size_t init = b.u32(0x0C);
    for (std::uint16_t i = 0; i < count; ++i) {
        const std::size_t o = init + std::size_t(i) * 8;
        const View list = b.sub(o + b.u32(o), b.u32(o + 4));
        m.materialLists.emplace_back(list.data, list.data + list.size);
    }
}

Model readBlocks(View v) {
    Model m;
    m.lists = v.starts("J3D2bdl4");
    const std::uint32_t blocks = v.u32(12);
    std::size_t at = 0x20;
    for (std::uint32_t i = 0; i < blocks && at + 8 <= v.size; ++i) { // Some tables count a block they do not have
        const std::uint32_t size = v.u32(at + 4);
        const View b = v.sub(at, size);
        // The arrays of some files end a few bytes behind the size of their block: they may read on into the file.
        if (b.starts("INF1")) readInformation(m, b);
        else if (b.starts("VTX1")) readVertices(m, b);
        else if (b.starts("EVP1")) readEnvelopes(m, b);
        else if (b.starts("DRW1")) readDrawMatrices(m, b);
        else if (b.starts("JNT1")) readJoints(m, b);
        else if (b.starts("SHP1")) readShapes(m, b);
        else if (b.starts("MAT3")) readMaterials(m, b, kMat3);
        else if (b.starts("MAT2")) readMaterials(m, b, kMat2);
        else if (b.starts("MDL3")) readLists(m, b);
        else if (b.starts("TEX1")) readImages(m, b);
        else throw FormatError("unknown block in a model");
        at += size;
    }
    return m;
}

} // namespace

bool isModel(View v) { return v.size >= 0x20 && (v.starts("J3D2bmd3") || v.starts("J3D2bdl4") || v.starts("J3D2bmd2") || v.starts("J3D1bmd1")); }
bool isMaterialTable(View v) { return v.size >= 0x20 && (v.starts("J3D2bmt3") || v.starts("J3D2bmt2")); }

Image readImage(View v, std::size_t o, std::string name) {
    Image t;
    t.name = std::move(name);
    t.format = v.u8(o);
    t.alphaKind = v.u8(o + 1);
    t.width = v.u16(o + 2);
    t.height = v.u16(o + 4);
    t.wrapS = v.u8(o + 6);
    t.wrapT = v.u8(o + 7);
    t.paletteFormat = v.u8(o + 9);
    t.paletteEntries = v.u16(o + 10);
    const std::uint32_t palette = v.u32(o + 12);
    t.edgeLod = v.u8(o + 17);
    t.biasClamp = v.u8(o + 18);
    t.anisotropy = v.u8(o + 19);
    t.minFilter = v.u8(o + 20);
    t.magFilter = v.u8(o + 21);
    t.minLod = float(v.s8(o + 22)) / 8;
    t.maxLod = float(v.s8(o + 23)) / 8;
    t.levels = v.u8(o + 24) ? v.u8(o + 24) : 1;
    t.lodBias = float(v.s16(o + 26)) / 100;
    std::uint32_t pixels = v.u32(o + 28);
    if (!pixels) pixels = 0x20;
    std::size_t size = 0;
    for (std::uint8_t level = 0; level < t.levels; ++level) size += levelBytes(t.format, levelSize(t.width, level), levelSize(t.height, level));
    const View p = v.sub(o + pixels, std::min(size, v.size - std::min(v.size, o + std::size_t(pixels))));
    if (p.size < size) throw FormatError("image " + t.name + " ends outside of its file");
    t.pixels.assign(p.data, p.data + p.size);
    if (usesPalette(t.format) && t.paletteEntries) {
        const View c = v.sub(o + palette, std::size_t(t.paletteEntries) * 2);
        t.palette.assign(c.data, c.data + c.size);
    }
    return t;
}

Model readModel(View v) {
    if (!isModel(v)) throw FormatError("no model file");
    if (v.starts("J3D1bmd1")) throw FormatError("a model of the first version");
    return readBlocks(v);
}

Model readTable(View v) {
    if (!isMaterialTable(v)) throw FormatError("no material table");
    return readBlocks(v);
}

} // namespace ww::convert
