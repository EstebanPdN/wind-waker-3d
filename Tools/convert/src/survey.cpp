// What the disc asks of the graphics chip: counts of every feature its models use.
#include "image.hpp"
#include "model_file.hpp"
#include "source_files.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

namespace ww::convert {
namespace {

struct Count {
    std::map<std::string, std::pair<std::size_t, std::string>> of; // How often, and one example
    void add(const std::string& key, const std::string& example, std::size_t n = 1) {
        auto& e = of[key];
        if (!e.first) e.second = example;
        e.first += n;
    }
    void print(const char* title, std::size_t limit = 60) const {
        std::vector<std::pair<std::string, std::pair<std::size_t, std::string>>> rows(of.begin(), of.end());
        std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.first > b.second.first; });
        std::printf("\n%s (%zu different)\n", title, rows.size());
        for (std::size_t i = 0; i < rows.size() && i < limit; ++i)
            std::printf("  %7zu  %s   [%s]\n", rows[i].second.first, rows[i].first.c_str(), rows[i].second.second.c_str());
        if (rows.size() > limit) std::printf("  ... %zu more\n", rows.size() - limit);
    }
};

const char* const colorInput[16] = {"CPREV", "APREV", "C0", "A0", "C1", "A1", "C2", "A2", "TEXC", "TEXA", "RASC", "RASA", "ONE", "HALF", "KONST", "ZERO"};
const char* const alphaInput[8] = {"APREV", "A0", "A1", "A2", "TEXA", "RASA", "KONST", "ZERO"};

std::string konstName(unsigned k, bool alpha) {
    static const char* const part[8] = {"1", "7/8", "3/4", "5/8", "1/2", "3/8", "1/4", "1/8"};
    if (k < 8) return part[k];
    if (!alpha && k >= 12 && k < 16) return "K" + std::to_string(k - 12);
    if (k >= 16 && k < 32) return "K" + std::to_string((k - 16) & 3) + "." + "rgba"[(k - 16) >> 2];
    return "?" + std::to_string(k);
}

std::string term(const std::string& a, const std::string& b, const std::string& c, const std::string& d, unsigned op, unsigned bias, unsigned scale, unsigned clamp, unsigned out) {
    static const char* const reg[4] = {"PREV", "R0", "R1", "R2"};
    static const char* const scaleName[4] = {"", " x2", " x4", " /2"};
    std::string s;
    if (op > 1) s = d + " + (cmp" + std::to_string(op) + "(" + a + "," + b + ") ? " + c + " : 0)";
    else {
        std::string mix;
        if (c == "ZERO") mix = a;
        else if (c == "ONE" || c == "1") mix = b;
        else if (a == "ZERO" && b == "ZERO") mix = "ZERO";
        else if (a == "ZERO") mix = b + "*" + c;
        else if (b == "ZERO") mix = a + "*(1-" + c + ")";
        else mix = "mix(" + a + "," + b + "," + c + ")";
        if (d == "ZERO") s = (op ? "-" : "") + mix;
        else if (mix == "ZERO") s = d;
        else s = d + (op ? " - " : " + ") + mix;
        if (bias == 1) s += " +.5";
        if (bias == 2) s += " -.5";
        s += scaleName[scale & 3];
    }
    if (!clamp) s += " noclamp";
    return std::string(reg[out & 3]) + "=" + s;
}

} // namespace

std::string describeProgram(const Material& m) {
    std::ostringstream o;
    for (std::size_t i = 0; i < m.stages.size(); ++i) {
        const Stage& s = m.stages[i];
        const Order& r = m.orders[i];
        const auto color = [&](unsigned n) {
            std::string t = colorInput[n & 15];
            if (n == 14) t = konstName(m.konstColor[i], false);
            if (n == 8 || n == 9) t += std::to_string(r.map);
            if (n == 10 || n == 11) t += r.channel == 4 ? "0" : r.channel == 5 ? "1" : "?" + std::to_string(r.channel);
            return t;
        };
        const auto alpha = [&](unsigned n) {
            std::string t = alphaInput[n & 7];
            if (n == 6) t = konstName(m.konstAlpha[i], true);
            if (n == 4) t += std::to_string(r.map);
            if (n == 5) t += r.channel == 4 ? "0" : r.channel == 5 ? "1" : "?" + std::to_string(r.channel);
            return t;
        };
        if (i) o << " | ";
        o << term(color(s.color[0]), color(s.color[1]), color(s.color[2]), color(s.color[3]), s.colorOp, s.colorBias, s.colorScale, s.colorClamp, s.colorOut) << " ; "
          << term(alpha(s.alpha[0]), alpha(s.alpha[1]), alpha(s.alpha[2]), alpha(s.alpha[3]), s.alphaOp, s.alphaBias, s.alphaScale, s.alphaClamp, s.alphaOut);
        const auto& t = m.swapTable[m.swaps[i].texture & 3];
        if (t != std::array<std::uint8_t, 4>{0, 1, 2, 3} && r.map != 0xFF) {
            o << " tex.";
            for (auto c : t) o << "rgba"[c & 3];
        }
        const auto& ras = m.swapTable[m.swaps[i].raster & 3];
        if (ras != std::array<std::uint8_t, 4>{0, 1, 2, 3} && r.channel != 0xFF) {
            o << " ras.";
            for (auto c : ras) o << "rgba"[c & 3];
        }
        if (m.indirect.enabled && m.indirect.stages) {
            const auto& u = m.indirect.use[i];
            if (u.matrix || u.alpha || u.previous || u.wrapS || u.wrapT) o << " ind(" << int(u.stage) << ",m" << int(u.matrix) << ",w" << int(u.wrapS) << int(u.wrapT) << (u.previous ? ",prev" : "") << ")";
        }
    }
    return o.str();
}

int survey(const Disc& disc, const std::string& programs) {
    std::mutex lock;
    std::size_t models = 0, bdl = 0, tables = 0, materials = 0, shapes = 0, packets = 0, triangles = 0, corners = 0, imagesSeen = 0, imageBytes = 0;
    Count kinds, stages, maps, coords, channelsUsed, generators, matrixInfo, alphaTests, blends, depths, fogs, channels, channelCounts, formats, attributes, positions, packetMatrices, packetsPerShape, primitives, program, modes, culls, indirect, folders, uses, konstants, early, registersUsed, levels, sizes, filters, wraps, failures, sources;
    std::map<std::size_t, std::size_t> uniqueImages;
    eachFile(disc, [&](const SourceFile& f) {
        if (isMaterialTable(f.data)) { const std::lock_guard hold(lock); ++tables; folders.add("material table in " + f.folder, f.path); return; }
        if (!isModel(f.data)) return;
        Model m;
        try {
            m = readModel(f.data);
        } catch (const std::exception& e) {
            const std::lock_guard hold(lock);
            failures.add(e.what(), f.path);
            return;
        }
        const std::lock_guard hold(lock);
        ++models;
        bdl += m.lists;
        folders.add(f.folder + (m.lists ? " (bdl)" : " (bmd)"), f.path);
        std::string att;
        for (const VertexFormat& v : m.formats) {
            std::ostringstream o;
            o << v.attribute << ":" << v.components << "/" << v.number << "/" << int(v.fraction);
            attributes.add(o.str(), f.path);
        }
        for (const Shape& s : m.shapes) {
            ++shapes;
            std::ostringstream key;
            for (const VertexUse& u : s.uses) key << u.attribute << (u.kind == 1 ? "d" : u.kind == 2 ? "b" : u.kind == 3 ? "w" : "-") << " ";
            uses.add(key.str(), f.path);
            packetsPerShape.add(std::to_string(s.packets.size()), f.path);
            for (const Packet& p : s.packets) {
                ++packets;
                std::set<std::uint16_t> used;
                for (const Corner& c : p.corners) used.insert(std::uint16_t(c.index[0] / 3));
                packetMatrices.add("kind " + std::to_string(s.matrixKind) + ", " + std::to_string(p.matrices.size()) + " matrices", f.path);
                corners += p.corners.size();
                for (const Primitive& q : p.primitives) {
                    primitives.add(std::to_string(q.kind), f.path);
                    if (q.kind == src::Strip || q.kind == src::Fan) triangles += q.count - 2;
                    else if (q.kind == src::Triangles) triangles += q.count / 3;
                    else if (q.kind == src::Quads) triangles += q.count / 2;
                }
            }
        }
        // Coordinates made from a normal or a place use one matrix, that of the material's joint, for the whole mesh.
        {
            std::uint16_t joint = 0, last = 0, material = 0;
            std::vector<std::uint16_t> above;
            for (const Node& n : m.nodes) {
                if (n.type == 1) above.push_back(joint), joint = last;
                if (n.type == 2 && !above.empty()) last = joint, joint = above.back(), above.pop_back();
                if (n.type == 0x10) last = n.value;
                if (n.type == 0x11) material = n.value;
                if (n.type != 0x12) continue;
                const Material& t = m.materials.at(material);
                const Shape& s = m.shapes.at(n.value);
                std::string made;
                for (const Coordinate& c : t.coordinates) {
                    if (c.source != src::FromNormal && c.source != src::FromPosition) continue;
                    const std::size_t k = std::size_t(c.matrix - 30) / 3;
                    const int info = c.matrix != 60 && k < 8 && t.matrices[k] ? t.matrices[k]->info & 0x3F : -1;
                    made += std::string(c.source == src::FromNormal ? " normal " : " place ") + std::to_string(info);
                }
                if (made.empty()) continue;
                std::set<std::uint16_t> used;
                bool weighted = false, other = false;
                for (const Packet& q : s.packets)
                    for (std::uint16_t d : q.matrices) {
                        if (d == 0xFFFF) continue;
                        const DrawMatrix& w = m.drawMatrices.at(d);
                        weighted |= w.weighted;
                        other |= !w.weighted && w.index != joint;
                        used.insert(d);
                    }
                made += s.matrixKind == 3 ? "; several matrices" : "; one matrix";
                made += weighted ? ", weighted" : other ? ", another joint than the material's" : ", the material's joint";
                sources.add(made, f.path + " " + t.name);
            }
        }
        for (const Material& t : m.materials) {
            ++materials;
            const std::string where = f.path + " " + t.name;
            modes.add("mode " + std::to_string(t.mode) + " blend " + std::to_string(t.blend.mode) + " depth write " + std::to_string(t.depth.write), where);
            culls.add(std::to_string(t.cull), where);
            stages.add(std::to_string(t.stages.size()), where);
            std::set<unsigned> usedMaps, usedCoords, usedChannels;
            std::set<std::string> usedRegisters;
            for (std::size_t i = 0; i < t.stages.size(); ++i) {
                if (t.orders[i].map != 0xFF) usedMaps.insert(t.orders[i].map);
                if (t.orders[i].coordinate != 0xFF && t.orders[i].map != 0xFF) usedCoords.insert(t.orders[i].coordinate);
                bool raster = false;
                for (auto c : t.stages[i].color) { raster |= c == 10 || c == 11; if (c >= 2 && c < 8) usedRegisters.insert("C" + std::to_string((c - 2) / 2)); if (c == 14 && t.konstColor[i] >= 12) usedRegisters.insert("K" + std::to_string((t.konstColor[i] - 12) & 3)); }
                for (auto c : t.stages[i].alpha) { raster |= c == 5; if (c >= 1 && c < 4) usedRegisters.insert("A" + std::to_string(c - 1)); if (c == 6 && t.konstAlpha[i] >= 16) usedRegisters.insert("KA" + std::to_string((t.konstAlpha[i] - 16) & 3)); }
                if (raster) usedChannels.insert(t.orders[i].channel);
            }
            std::string r;
            for (const auto& s : usedRegisters) r += s + " ";
            registersUsed.add(r, where);
            maps.add(std::to_string(usedMaps.size()), where);
            coords.add(std::to_string(usedCoords.size()), where);
            std::string ch;
            for (unsigned c : usedChannels) ch += std::to_string(c) + " ";
            channelsUsed.add(ch.empty() ? "none" : ch, where);
            channelCounts.add(std::to_string(t.channelCount), where);
            for (std::size_t i = 0; i < t.coordinates.size(); ++i) {
                const Coordinate& c = t.coordinates[i];
                std::ostringstream o;
                o << "type " << int(c.type) << " source " << int(c.source) << " matrix ";
                if (c.matrix == 60) o << "identity";
                else {
                    const std::size_t n = std::size_t(c.matrix - 30) / 3;
                    o << "yes";
                    if (n < 8 && t.matrices[n]) o << " info " << int(t.matrices[n]->info & 0x7F) << ((t.matrices[n]->info & 0x80) ? "+maya" : "") << " projection " << int(t.matrices[n]->projection);
                    else o << " missing";
                }
                generators.add(o.str(), where);
            }
            const auto channelText = [](const Channel& c) {
                std::ostringstream o;
                o << "lit " << int(c.lit) << " mat " << (c.materialSource ? "vtx" : "reg") << " amb " << (c.ambientSource ? "vtx" : "reg") << " mask " << int(c.lightMask) << " diff " << int(c.diffuse) << " attn " << int(c.attenuation);
                return o.str();
            };
            for (int c = 0; c < t.channelCount * 2 && c < 4; ++c) channels.add(std::string(c & 1 ? "alpha" : "color") + std::to_string(c / 2) + ": " + channelText(t.channel[std::size_t(c)]), where);
            { std::ostringstream o; o << int(t.alphaTest.compare0) << "(" << int(t.alphaTest.reference0) << ") op" << int(t.alphaTest.op) << " " << int(t.alphaTest.compare1) << "(" << int(t.alphaTest.reference1) << ")"; alphaTests.add(o.str(), where); }
            { std::ostringstream o; o << "mode " << int(t.blend.mode) << " src " << int(t.blend.source) << " dst " << int(t.blend.destination) << " logic " << int(t.blend.logic); blends.add(o.str(), where); }
            { std::ostringstream o; o << "test " << int(t.depth.test) << " func " << int(t.depth.compare) << " write " << int(t.depth.write); depths.add(o.str(), where); }
            { std::ostringstream o; o << "type " << int(t.fog.type) << " adjust " << int(t.fog.adjust); fogs.add(o.str(), where); }
            early.add(t.depthBeforeTexture ? "before" : "after", where);
            if (t.indirect.enabled && t.indirect.stages) indirect.add(std::to_string(t.indirect.stages) + " stages", where);
            program.add(describeProgram(t), where);
        }
        for (const Image& t : m.images) {
            ++imagesSeen;
            imageBytes += t.pixels.size();
            std::size_t h = 1469598103934665603ull;
            for (auto b : t.pixels) h = (h ^ b) * 1099511628211ull;
            for (auto b : t.palette) h = (h ^ b) * 1099511628211ull;
            if (uniqueImages.emplace(h, t.pixels.size()).second) {
                formats.add(formatName(t.format), f.path + " " + t.name, 1);
                levels.add(std::to_string(t.levels), f.path + " " + t.name);
                sizes.add(std::to_string(t.width) + "x" + std::to_string(t.height), f.path + " " + t.name);
                filters.add("min " + std::to_string(t.minFilter) + " mag " + std::to_string(t.magFilter), f.path + " " + t.name);
                wraps.add(std::to_string(t.wrapS) + "," + std::to_string(t.wrapT), f.path + " " + t.name);
            }
        }
    });
    std::size_t uniqueBytes = 0;
    for (const auto& [h, n] : uniqueImages) uniqueBytes += n;
    std::printf("models %zu (BDL %zu), material tables %zu\nmaterials %zu, shapes %zu, packets %zu, corners %zu, triangles %zu\nimages %zu (%zu bytes), different images %zu (%zu bytes)\n",
                models, bdl, tables, materials, shapes, packets, corners, triangles, imagesSeen, imageBytes, uniqueImages.size(), uniqueBytes);
    failures.print("files that could not be read");
    folders.print("folders");
    attributes.print("vertex formats attribute:components/number/fraction");
    uses.print("attributes of a shape", 40);
    primitives.print("primitives");
    packetMatrices.print("matrices of a packet");
    packetsPerShape.print("packets of a shape", 20);
    modes.print("material mode");
    culls.print("culling");
    stages.print("combiner stages");
    maps.print("images of a material");
    coords.print("coordinates of a material");
    channelsUsed.print("raster colours read (4 colour 0, 5 colour 1)");
    channelCounts.print("channel count");
    channels.print("channels");
    generators.print("coordinate generators");
    sources.print("coordinates made from normals (n) and places, and the matrices of their meshes", 60);
    registersUsed.print("registers and konst colours read", 40);
    alphaTests.print("alpha tests");
    blends.print("blends");
    depths.print("depth modes");
    early.print("depth test");
    fogs.print("fog");
    indirect.print("indirect");
    formats.print("image formats (different images)");
    levels.print("image levels");
    filters.print("image filters");
    wraps.print("image wrap");
    sizes.print("image sizes", 25);
    std::printf("\ncombiner programs: %zu different\n", program.of.size());
    if (!programs.empty()) {
        std::vector<std::pair<std::size_t, std::string>> rows;
        for (const auto& [k, v] : program.of) rows.push_back({v.first, k + "   [" + v.second + "]"});
        std::sort(rows.rbegin(), rows.rend());
        if (FILE* out = std::fopen(programs.c_str(), "w")) {
            for (const auto& [n, s] : rows) std::fprintf(out, "%6zu  %s\n", n, s.c_str());
            std::fclose(out);
        }
    }
    return 0;
}

} // namespace ww::convert
