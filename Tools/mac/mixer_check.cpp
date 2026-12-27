// Gives the port's sound mixer the work that the Mac reference gave the GameCube's sound chip and compares the answers.
//
//   mixer_check <trace> [out.wav]        The trace comes from the reference (WW_SOUND_TRACE, switchwaker-reference.patch)
//
// The game writes into the records of the channels and so does the chip. What the game wrote is what differs between
// the chip's last answer and the next question; only that goes into the mixer's own records.
#include "port/host.hpp"
#include "port/mixer.hpp"

#include "JSystem/JAudio/JASDSPInterface.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using Voice = JASystem::DSPInterface::DSPBuffer;
using Echo = JASystem::DSPInterface::FXBuffer;

namespace {
constexpr unsigned kMemory = 64 << 20, kAram = 32 << 20;
std::vector<u8> gMain(kMemory), gAram(kAram);
Voice gMine[64], gTheirs[64];
Echo gEcho[4];
s16 gCurve[640], gPacked[32];

struct Gap {                                     // Between the two answers
    double theirs = 0, difference = 0, both = 0, mine = 0;
    int most = 0;
    void add(int a, int b) {
        mine += double(a) * a, theirs += double(b) * b, both += double(a) * b, difference += double(a - b) * (a - b);
        most = std::max(most, std::abs(a - b));
    }
};
} // namespace

namespace mixer { u8* mainMemory = gMain.data(); }
namespace os { unsigned char* aram(std::uint32_t address) { return gAram.data() + (address & (kAram - 1)); } }

int main(int argc, char** argv) {
    if (argc < 2) return std::fprintf(stderr, "mixer_check <trace> [out.wav]\n"), 2;
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return std::perror(argv[1]), 2;
    std::vector<u8> data;
    std::vector<s16> sound, wanted;
    std::map<std::string, std::pair<unsigned, unsigned>> fields; // Field of a record: seen, different
    unsigned part = 0, group = ~0u, first = 0;
    bool begun = false;
    std::vector<unsigned> asked;
    const auto letGo = [&] {                     // The channels asked for so far
        if (asked.empty()) return;
        mixer::mix(asked.front() & ~15u, 16);
        asked.clear();
    };
    char tag[5]{};
    u32 size;
    Gap all;
    std::vector<Gap> seconds;
    while (std::fread(tag, 1, 4, f) == 4 && std::fread(&size, 4, 1, f) == 1) {
        data.resize(size);
        if (std::fread(data.data(), 1, size, f) != size) break;
        const std::string kind = tag;
        if (kind == "CURV") std::memcpy(gCurve, data.data(), std::min<u32>(size, sizeof gCurve));
        else if (kind == "PACK") std::memcpy(gPacked, data.data(), std::min<u32>(size, sizeof gPacked)), mixer::tables(64, gMine, gCurve, gPacked, gEcho);
        else if (kind == "LEVL") { float v; std::memcpy(&v, data.data(), 4); mixer::level(v); std::printf("level %.3f\n", v); }
        else if (kind == "MAIN" || kind == "ARAM") {
            u32 at;
            std::memcpy(&at, data.data(), 4);
            std::memcpy((kind == "MAIN" ? gMain.data() : gAram.data()) + at, data.data() + 4, size - 4);
        } else if (kind == "ECHO") {
            const Echo* now = reinterpret_cast<const Echo*>(data.data());
            for (unsigned i = 0; i < 4; ++i)
                if (std::memcmp(now + i, gEcho + i, sizeof(Echo))) {
                    std::printf("part %u echo %u: mode %d, %d blocks at %x, to %04x %d and %04x %d, taps", part, i, int(now[i].field_0x0), int(now[i].field_0x2), u32(now[i].field_0x4),
                                u16(s16(now[i].field_0x8)), int(now[i].field_0xa), u16(s16(now[i].field_0xc)), int(now[i].field_0xe));
                    for (const auto& t : now[i].field_0x10) std::printf(" %d", int(t));
                    std::printf("\n");
                    if (u32(now[i].field_0x4)) std::memset(gMain.data() + u32(now[i].field_0x4), 0, u32(now[i].field_0x2) * 160);
                    gEcho[i] = now[i];
                }
            mixer::beginPart(), begun = true, group = 0;
        } else if (kind == "VOIC") {
            u32 i;
            std::memcpy(&i, data.data(), 4);
            const u8 *now = data.data() + 4, *before = reinterpret_cast<const u8*>(&gTheirs[i]);
            u8* mine = reinterpret_cast<u8*>(&gMine[i]);
            const bool starts = u16(reinterpret_cast<const Voice*>(now)->field_0x8);
            for (unsigned b = 0; b < sizeof(Voice); ++b)
                if (starts || now[b] != before[b]) mine[b] = now[b];
            asked.push_back(i);
        } else if (kind == "DONE") {
            letGo();
            u32 i;
            std::memcpy(&i, data.data(), 4);
            std::memcpy(&gTheirs[i], data.data() + 4, sizeof(Voice));
            const Voice &a = gMine[i], &b = gTheirs[i];
            const auto check = [&](const char* name, long x, long y) {
                auto& n = fields[name];
                ++n.first;
                if (x != y && !n.second++) std::printf("part %u channel %u, kind %u: %s is %ld, shall be %ld\n", part, i, unsigned(u16(b.field_0x100)), name, x, y);
            };
            check("done", u16(a.field_0x2), u16(b.field_0x2));
            check("position", s16(a.field_0x60), s16(b.field_0x60));
            check("last sample", s16(a.field_0x66), s16(b.field_0x66));
            check("ring", u32(a.field_0x6c), u32(b.field_0x6c));
            check("rest", u32(a.field_0x74), u32(b.field_0x74));
            check("volume", s16(a.field_0x54), s16(b.field_0x54));
            for (unsigned w = 0; w < 6; ++w) check("way", u16((&a.field_0x10[0][0])[w * 4 + 2]), u16((&b.field_0x10[0][0])[w * 4 + 2]));
        } else if (kind == "HEAR" && begun) {
            s16 l[80], r[80];
            const s16* t = reinterpret_cast<const s16*>(data.data());
            mixer::endPart(l, r);
            for (unsigned i = 0; i < 80; ++i) {
                const s16 tl = s16(__builtin_bswap16(u16(t[i]))), tr = s16(__builtin_bswap16(u16(t[80 + i])));
                if (seconds.size() <= part / 400) seconds.emplace_back();
                for (Gap* g : {&all, &seconds[part / 400]}) g->add(l[i], tl), g->add(r[i], tr);
                if (!first && (std::abs(l[i] - tl) > 8 || std::abs(r[i] - tr) > 8)) {
                    first = part;
                    std::printf("part %u: first difference above 8 at sample %u: %d %d, shall be %d %d\n", part, i, l[i], r[i], tl, tr);
                }
                sound.push_back(l[i]), sound.push_back(r[i]), wanted.push_back(tl), wanted.push_back(tr);
            }
            ++part, begun = false;
        }
    }
    std::fclose(f);
    for (const auto& [name, n] : fields) std::printf("%-12s %u of %u different\n", name.c_str(), n.second, n.first);
    const auto line = [](const char* name, unsigned n, const Gap& g) {
        std::printf("%s %u: louder by %.4f, alike %.5f, noise %.1f dB under the sound, most %d\n", name, n, std::sqrt(g.mine / (g.theirs + 1)), g.both / (std::sqrt(g.mine * g.theirs) + 1),
                    -10 * std::log10((g.difference + 1e-9) / (g.theirs + 1)), g.most);
    };
    for (unsigned i = 0; i < seconds.size(); ++i) line("second", i, seconds[i]);
    line("parts", part, all);
    if (argc > 2) {
        std::FILE* o = std::fopen(argv[2], "wb");
        if (!o) return std::perror(argv[2]), 2;
        std::fwrite(sound.data(), 2, sound.size(), o), std::fclose(o);
    }
    return all.difference * 1000 > all.theirs;   // Alike to 30 dB
}
