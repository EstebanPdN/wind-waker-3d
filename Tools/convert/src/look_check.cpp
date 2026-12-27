// Checks of the look compiler: the source's colour arithmetic and the PICA's, both in whole numbers, side by side.
#include "look.hpp"
#include "render/parameters.hpp"
#include "disc.hpp"
#include "source_files.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>
#include <sstream>

namespace ww::convert {

using namespace native;

std::vector<std::pair<std::uint8_t, std::uint8_t>> imagesOf(const Program& p) {
    std::vector<std::pair<std::uint8_t, std::uint8_t>> v;
    for (const Program::Step& s : p.steps)
        if (s.map != 0xFF && std::find(v.begin(), v.end(), std::pair{s.map, s.coordinate}) == v.end()) v.push_back({s.map, s.coordinate});
    return v;
}

// The source's combiner, as the GameCube computes it: inputs a, b, c of 8 bits, d of 11 with sign.
std::array<int, 4> sourceColor(const Program& p, const Colors& colors, const Sample& sample) {
    std::array<std::array<int, 4>, 4> reg{}; // Result, C0, C1, C2
    for (std::size_t c = 0; c < 4; ++c) {
        reg[0][c] = colors.reg[3][c];
        for (std::size_t r = 0; r < 3; ++r) reg[r + 1][c] = colors.reg[r][c];
    }
    const auto images = imagesOf(p);
    for (const Program::Step& s : p.steps) {
        const Stage& t = s.stage;
        std::array<int, 4> image{255, 255, 255, 255}, raster{};
        if (s.map != 0xFF) {
            const std::size_t n = std::size_t(std::find(images.begin(), images.end(), std::pair{s.map, s.coordinate}) - images.begin());
            for (std::size_t c = 0; c < 4; ++c) image[c] = sample.image[n][s.texture[c]];
        }
        if (s.raster)
            for (std::size_t c = 0; c < 4; ++c) raster[c] = sample.raster[s.rasterPart[c]];
        const auto konst = [&](unsigned k, std::size_t c) {
            static constexpr int part[8]{255, 223, 191, 159, 128, 96, 64, 32};
            if (k < 8) return part[k];
            if (k >= 12 && k < 16 && c < 3) return int(colors.konst[k - 12][c]);
            return int(colors.konst[(k - 16) & 3][(k - 16) >> 2 & 3]);
        };
        const auto colorInput = [&](unsigned n, std::size_t c) -> int {
            switch (n) {
            case 8: return image[c];
            case 9: return image[3];
            case 10: return raster[c];
            case 11: return raster[3];
            case 12: return 255;
            case 13: return 128;
            case 14: return konst(s.konstColor, c);
            case 15: return 0;
            default: return reg[n / 2][n & 1 ? 3 : c];
            }
        };
        const auto alphaInput = [&](unsigned n) -> int {
            switch (n) {
            case 4: return image[3];
            case 5: return raster[3];
            case 6: return konst(s.konstAlpha, 3);
            case 7: return 0;
            default: return reg[n][3];
            }
        };
        const auto combine = [&](int a, int b, int c, int d, unsigned op, unsigned bias, unsigned scale, bool clamp, int x, int y) {
            int r;
            a &= 255, b &= 255, c &= 255;
            if (op > 1) r = d + (x > y ? c : 0);
            else {
                const int w = c + (c >> 7), shift = scale == 1 ? 1 : scale == 2 ? 2 : 0;
                int m = (a * (256 - w) + b * w) << shift;
                m += scale == 3 ? 0 : op ? 127 : 128;
                m >>= 8;
                r = ((d + (bias == 1 ? 128 : bias == 2 ? -128 : 0)) << shift) + (op ? -m : m);
                if (scale == 3) r >>= 1;
            }
            return clamp ? std::clamp(r, 0, 255) : std::clamp(r, -1024, 1023);
        };
        std::array<int, 4> result{};
        const int redA = colorInput(t.color[0], 0) & 255, redB = colorInput(t.color[1], 0) & 255;
        for (std::size_t c = 0; c < 3; ++c)
            result[c] = combine(colorInput(t.color[0], c), colorInput(t.color[1], c), colorInput(t.color[2], c), colorInput(t.color[3], c),
                                t.colorOp, t.colorBias, t.colorScale, t.colorClamp, redA, redB);
        const bool own = t.alphaOp == 14;
        result[3] = combine(alphaInput(t.alpha[0]), alphaInput(t.alpha[1]), alphaInput(t.alpha[2]), alphaInput(t.alpha[3]), t.alphaOp, t.alphaBias, t.alphaScale, t.alphaClamp,
                            own ? alphaInput(t.alpha[0]) & 255 : redA, own ? alphaInput(t.alpha[1]) & 255 : redB);
        for (std::size_t c = 0; c < 3; ++c) reg[t.colorOut & 3][c] = result[c];
        reg[t.alphaOut & 3][3] = result[3];
    }
    std::array<int, 4> out{};
    const Stage& last = p.steps.back().stage;
    for (std::size_t c = 0; c < 3; ++c) out[c] = reg[last.colorOut & 3][c] & 255;
    out[3] = reg[last.alphaOut & 3][3] & 255;
    if (p.fogged)
        for (std::size_t c = 0; c < 3; ++c) out[c] = (out[c] * (255 - sample.fog) + colors.fog[c] * sample.fog + 127) / 255;
    return out;
}

std::array<std::uint8_t, P_Count> parametersOf(const Look& look, const Colors& c) {
    Registers r{};
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t n = 0; n < 3; ++n) r.color[n][i] = c.reg[n][i];
        for (std::size_t n = 0; n < 4; ++n) r.konst[n][i] = c.konst[n][i];
        r.fog[i] = c.fog[i], r.material[i] = c.material[i], r.ambient[i] = c.ambient[i];
    }
    std::uint8_t v[P_Count];
    native::parametersOf(look, r, v);
    return std::to_array(v);
}

// The PICA's combiners: 8 bits everywhere, a stage's result clamped before and after its scale.
std::array<int, 4> picaColor(const Program& p, const Look& look, const Colors& colors, const Sample& sample) {
    const auto v = parametersOf(look, colors);
    const auto images = imagesOf(p);
    std::array<int, 4> primary{}, previous{}, buffer{}, nextBuffer{};
    for (std::size_t c = 0; c < 4; ++c) {
        const int raster = look.flags & LookFogInPrimary && look.low[c] == P_Zero && look.high[c] == P_One && c == 3 ? sample.fog : sample.raster[look.select[c] & 3];
        primary[c] = (v[look.low[c]] * (255 - raster) + v[look.high[c]] * raster + 127) / 255;
        nextBuffer[c] = v[look.bufferColor[c]];
    }
    std::array<std::array<int, 4>, 3> unit{};
    for (std::size_t u = 0; u < 3; ++u) {
        if (look.unit[u] == U_FogRamp) unit[u] = {255, 255, 255, sample.fog};
        else if (look.unit[u] != U_None) {
            const std::pair<std::uint8_t, std::uint8_t> pair{std::uint8_t(look.unit[u] - U_Material), look.coordinate[u].source};
            const std::size_t n = std::size_t(std::find(images.begin(), images.end(), pair) - images.begin());
            for (std::size_t c = 0; c < 4; ++c) unit[u][c] = sample.image[n][c];
        }
    }
    for (std::size_t i = 0; i < look.stageCount; ++i) {
        const LookStage& s = look.stage[i];
        std::array<int, 4> constant{}, out{};
        for (std::size_t c = 0; c < 4; ++c) constant[c] = v[s.constant[c]];
        const auto from = [&](std::uint32_t code) -> const std::array<int, 4>& {
            switch (code) {
            case 0: return primary;
            case 3: case 4: case 5: return unit[code - 3];
            case 13: return buffer;
            case 14: return constant;
            case 15: return previous;
            default: std::fprintf(stderr, "bad combiner source %u\n", code); std::abort();
            }
        };
        const auto run = [&](std::uint32_t op, std::uint32_t scale, int x, int y, int z) {
            int r = 0;
            switch (op) {
            case 0: r = x; break;
            case 1: r = x * y / 255; break;
            case 2: r = std::min(255, x + y); break;
            case 3: r = std::clamp(x + y - 128, 0, 255); break;
            case 4: r = (x * z + y * (255 - z)) / 255; break;
            case 5: r = std::max(0, x - y); break;
            case 8: r = std::min(255, (x * y + 255 * z) / 255); break;
            case 9: r = std::min(255, x + y) * z / 255; break;
            default: std::abort();
            }
            return std::min(255, r << scale);
        };
        const auto pick = [&](bool alpha, unsigned k, std::size_t c) {
            const auto& value = from(s.source >> ((alpha ? 16 : 0) + 4 * k) & 15);
            const std::uint32_t code = s.operand >> ((alpha ? 12 : 0) + 4 * k) & 15;
            static constexpr int colorPart[7]{-1, 3, 0, -2, 1, -2, 2}, alphaPart[4]{3, 0, 1, 2};
            const int part = alpha ? alphaPart[code >> 1] : colorPart[code >> 1];
            const int x = value[part < 0 ? c : std::size_t(part)];
            return code & 1 ? 255 - x : x;
        };
        for (std::size_t c = 0; c < 3; ++c) out[c] = run(s.combiner & 15, s.scale & 3, pick(false, 0, c), pick(false, 1, c), pick(false, 2, c));
        out[3] = run(s.combiner >> 16 & 15, s.scale >> 16 & 3, pick(true, 0, 3), pick(true, 1, 3), pick(true, 2, 3));
        buffer = nextBuffer; // What a stage keeps is seen by the stage after the next
        for (std::size_t c = 0; c < 3; ++c)
            if (look.bufferUpdate >> i & 1) nextBuffer[c] = out[c];
        if (look.bufferUpdate >> (4 + i) & 1) nextBuffer[3] = out[3];
        previous = out;
    }
    return previous;
}

double lookError(const Program& p, const Look& look, int samples) {
    std::mt19937 random(7);
    double sum = 0;
    for (int n = 0; n < samples; ++n) {
        Colors c;
        for (auto& r : c.reg)
            for (auto& v : r) v = std::int16_t(random() & 255);
        for (auto& k : c.konst)
            for (auto& v : k) v = std::uint8_t(random());
        for (std::size_t i = 0; i < 4; ++i) c.material[i] = std::uint8_t(random()), c.fog[i] = std::uint8_t(random());
        Sample s;
        for (auto& i : s.image)
            for (auto& v : i) v = std::uint8_t(random());
        for (std::size_t i = 0; i < 4; ++i) s.raster[i] = (i == 3 ? p.fixedAlpha : p.fixedColor) ? c.material[i] : std::uint8_t(random());
        s.fog = look.flags & LookFogless ? std::uint8_t(0) : std::uint8_t(random());
        const auto a = sourceColor(p, c, s), b = picaColor(p, look, c, s);
        for (std::size_t i = 0; i < 4; ++i) sum += std::abs(a[i] - b[i]);
    }
    return sum / (4.0 * samples);
}

namespace {

struct Row {
    std::size_t uses{};
    std::string example;
    std::vector<std::string> locations;
    Material material;
    Program program;
    CompiledLook result;
    double worst{}, average{};
};

std::string flagsText(const Look& l) {
    std::string s;
    if (l.flags & LookFogInPrimary) s += " vertex-fog";
    if (l.flags & LookAlphaDropped) s += " no-alpha";
    if (l.flags & LookFogless) s += " no-fog";
    if (l.flags & LookWarp) s += " warp";
    if (l.flags & LookApproximate) s += " approximate";
    return s;
}

} // namespace

std::string describeProgram(const Material& m);

// Compiles every different program of the disc and compares the result with the source on random pixels.
int checkLooks(const Disc& disc, const std::string& report) {
    std::map<std::string, Row> rows;
    std::size_t skipped = 0;
    std::mutex lock;
    eachFile(disc, [&](const SourceFile& f) {
        if (!isModel(f.data)) return;
        try {
            const Model m = readModel(f.data);
            for (const Material& t : m.materials) {
                const Program p = programOf(t);
                const std::string key = p.key();
                const std::lock_guard hold(lock);
                Row& r = rows[key];
                const std::string location = f.path + " " + t.name;
                if (!report.empty()) r.locations.push_back(location);
                ++r.uses;
                if (r.uses == 1 || location < r.example) {
                    r.example = location;
                    r.material = t;
                    r.program = p;
                }
            }
        } catch (const FormatError& error) {
            const std::lock_guard hold(lock);
            std::fprintf(stderr, "Could not check %s: %s\n", f.path.c_str(), error.what());
            ++skipped;
        }
    });
    std::mt19937 random(1);
    std::map<int, std::pair<std::size_t, std::size_t>> stages;
    std::map<std::string, std::pair<std::size_t, std::size_t>> problems, flags, selects;
    std::size_t good = 0, goodUses = 0, uses = 0;
    std::vector<Row*> order;
    for (auto& [k, r] : rows) order.push_back(&r);
    std::sort(order.begin(), order.end(), [](const Row* a, const Row* b) { return a->uses != b->uses ? a->uses > b->uses : a->example < b->example; });
    for (Row* r : order) {
        uses += r->uses;
        r->result = compileLook(r->program);
        const Look& look = r->result.look;
        if (!r->result.problem.empty()) {
            auto& e = problems[r->result.problem];
            ++e.first;
            e.second += r->uses;
        }
        if (!look.stageCount) { r->average = r->worst = 255; continue; }
        auto& e = stages[look.stageCount];
        ++e.first;
        e.second += r->uses;
        auto& g = flags[flagsText(look)];
        ++g.first;
        g.second += r->uses;
        std::string select;
        for (std::size_t c = 0; c < 4; ++c) select += look.low[c] == look.high[c] ? '-' : c == 3 && look.flags & LookFogInPrimary && look.low[c] == P_Zero && look.high[c] == P_One ? 'f' : "rgba"[look.select[c] & 3];
        auto& h = selects[select];
        ++h.first;
        h.second += r->uses;
        double sum = 0;
        std::size_t count = 0;
        for (int n = 0; n < 2000; ++n) {
            Colors c;
            for (std::size_t i = 0; i < 4; ++i) {
                for (std::size_t j = 0; j < 4; ++j) {
                    c.reg[i][j] = r->material.registers[i].r, c.reg[i][1] = r->material.registers[i].g, c.reg[i][2] = r->material.registers[i].b, c.reg[i][3] = r->material.registers[i].a;
                    c.konst[i][0] = r->material.konst[i].r, c.konst[i][1] = r->material.konst[i].g, c.konst[i][2] = r->material.konst[i].b, c.konst[i][3] = r->material.konst[i].a;
                }
                c.fog[i] = std::uint8_t(random());
            }
            const Color8 m = r->material.materialColor[0];
            c.material = {m.r, m.g, m.b, m.a};
            Sample s;
            for (auto& i : s.image)
                for (auto& v : i) v = std::uint8_t(random());
            for (auto& v : s.raster) v = std::uint8_t(random());
            if (r->program.fixedColor) s.raster[0] = m.r, s.raster[1] = m.g, s.raster[2] = m.b;
            if (r->program.fixedAlpha) s.raster[3] = m.a;
            // The reference still has fog even if the six available stages could not fit it.
            s.fog = std::uint8_t(random());
            const auto a = sourceColor(r->program, c, s), b = picaColor(r->program, look, c, s);
            for (std::size_t i = 0; i < (look.flags & LookAlphaDropped ? 3u : 4u); ++i) {
                const int d = std::abs(a[i] - b[i]);
                r->worst = std::max(r->worst, double(d));
                sum += d;
                ++count;
            }
        }
        r->average = sum / double(count);
        if (r->average < 2.0) {
            ++good;
            goodUses += r->uses;
        }
    }
    std::printf("programs %zu, materials %zu; within 2 of 255 on average: %zu programs, %zu materials\n", rows.size(), uses, good, goodUses);
    for (const auto& [n, c] : stages) std::printf("  %d stages: %zu programs, %zu materials\n", n, c.first, c.second);
    for (const auto& [n, c] : flags) std::printf("  flags [%s]: %zu programs, %zu materials\n", n.c_str(), c.first, c.second);
    for (const auto& [n, c] : selects) std::printf("  vertex colour %s: %zu programs, %zu materials\n", n.c_str(), c.first, c.second);
    for (const auto& [n, c] : problems) std::printf("  problem: %s: %zu programs, %zu materials\n", n.c_str(), c.first, c.second);
    if (!report.empty()) {
        if (FILE* out = std::fopen(report.c_str(), "w")) {
            for (const Row* r : order)
                std::fprintf(out, "%6zu  stages %d  average %.2f worst %.0f  effort %u%s%s%s  %s   [%s]\n", r->uses, r->result.look.stageCount, r->average, r->worst, r->result.effort,
                             flagsText(r->result.look).c_str(), r->result.problem.empty() ? "" : "  PROBLEM ", r->result.problem.c_str(), describeProgram(r->material).c_str(), r->example.c_str());
            std::fprintf(out, "\n# Locations above the error threshold or using a fallback\n");
            std::fprintf(out, "# mean\tworst\tissue\tasset and material\n");
            for (Row* r : order) {
                if (r->average < 2.0 && r->result.problem.empty()) continue;
                std::sort(r->locations.begin(), r->locations.end());
                for (const auto& location : r->locations)
                    std::fprintf(out, "%.4f\t%.0f\t%s\t%s\n", r->average, r->worst,
                                 r->result.problem.empty() ? "colour" : r->result.problem.c_str(), location.c_str());
            }
            const bool ok = !std::ferror(out);
            if (std::fclose(out) || !ok) return 1;
        } else return 1;
    }
    return skipped || rows.empty() ? 1 : 0;
}

} // namespace ww::convert
