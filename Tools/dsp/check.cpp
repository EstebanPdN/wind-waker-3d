// Runs the program of the 3DS's sound chip (Source/dsp) in Teakra on a trace of the game's sound and compares it with the
// port's own mixer: every sample, every field of the channels' records.
//
//   Tools/dsp/check.sh <trace> [parts] [seed] [what]  Traces: Tools/mac/mixer_check.sh
//
// With a seed the channels are changed at random, for both alike: what no trace has is heard as well (delay lines, both
// filters, fast pitches, glides in a room, plain samples, waves, channels that leave). Not louder than the game, as the
// chip limits a buffer to 16 bits with every channel and the port's mixer only at the end.
#include "port/host.hpp"
#include "port/mixer.hpp"
#undef WW_PORT_MIXER_HPP
#define mixer chipside                           // mixer.cpp a second time, with records of its own
#include "port/mixer.hpp"
#undef mixer

#include "../../Source/dsp/game_protocol.h"
#include "JSystem/JAudio/JASDSPInterface.h"

#include "../../Source/dsp/random_channels.hpp"
#include "load.hpp"

#include <teakra/teakra.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using Voice = JASystem::DSPInterface::DSPBuffer;
using Echo = JASystem::DSPInterface::FXBuffer;

namespace {
constexpr unsigned kMemory = 64 << 20, kAram = 32 << 20, kSounds = 0x20000000;
std::vector<u8> gMain(kMemory), gAram(kAram), gChipMemory(Teakra::DspMemorySize);
Voice gMine[64], gChips[64], gTheirs[64];
Echo gEcho[4];
s16 gCurve[640], gPacked[32];
u16 gList[GAME_LIST_WORDS];
unsigned long gOutside;

u16* word(unsigned at) { return reinterpret_cast<u16*>(gChipMemory.data() + 0x40000) + at; }
u32 sound(u32 at) {
    if (at - kSounds >= kAram) return ++gOutside, 0;
    return at - kSounds;
}

} // namespace

namespace mixer { u8* mainMemory = gMain.data(); }
namespace chipside { u8* mainMemory = gMain.data(); }
namespace os { unsigned char* aram(std::uint32_t address) { return gAram.data() + (address & (kAram - 1)); } }

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const unsigned most = argc > 3 ? std::atoi(argv[3]) : ~0u, seed = argc > 4 ? std::atoi(argv[4]) : 0;
    gRandom = seed * 7919;
    if (argc > 5) gWhat = std::atoi(argv[5]);
    std::FILE* f = std::fopen(argv[2], "rb");
    if (!f) return std::perror(argv[2]), 2;
    if (!load(argv[1], gChipMemory.data())) return std::perror(argv[1]), 2;

    Teakra::Teakra chip({gChipMemory.data()});
    Teakra::AHBMCallback memory;
    memory.read8 = [](u32 a) { return gAram[sound(a)]; };
    memory.read16 = [](u32 a) { u16 v; std::memcpy(&v, &gAram[sound(a)], 2); return v; };
    memory.read32 = [](u32 a) { u32 v; std::memcpy(&v, &gAram[sound(a)], 4); return v; };
    memory.write8 = [](u32, u8) { ++gOutside; };
    memory.write16 = [](u32, u16) { ++gOutside; };
    memory.write32 = [](u32, u32) { ++gOutside; };
    chip.SetAHBMCallback(memory);
    chip.SetAudioCallback([](std::array<std::int16_t, 2>) {});
    volatile u16* const box = word(GAME_BOX);
    for (unsigned i = 0; i < 2000 && box[GAME_MAGIC] != GAME_MAGIC_VALUE; ++i) {
        chip.Run(1000);
        for (u8 n = 0; n < 3; ++n)
            if (chip.RecvDataIsReady(n)) chip.RecvData(n);
    }
    if (box[GAME_MAGIC] != GAME_MAGIC_VALUE) return std::printf("the program does not start: %04x\n", unsigned(box[GAME_MAGIC])), 1;

    std::vector<u8> data;
    std::map<std::string, std::pair<unsigned, unsigned>> fields;
    std::vector<unsigned> asked;
    std::vector<unsigned> costs;
    unsigned part = 0, different = 0, worst = 0, voices = 0, mostVoices = 0;
    double error = 0, power = 0;
    bool begun = false, good = true;
    const auto letGo = [&] {
        if (asked.empty()) return;
        mixer::mix(asked.front() & ~15u, 16), chipside::describe(asked.front() & ~15u, 16, kSounds);
        asked.clear();
    };
    char tag[5]{};
    u32 size;
    while (part < most && std::fread(tag, 1, 4, f) == 4 && std::fread(&size, 4, 1, f) == 1) {
        data.resize(size);
        if (std::fread(data.data(), 1, size, f) != size) break;
        const std::string kind = tag;
        if (kind == "CURV") std::memcpy(gCurve, data.data(), std::min<u32>(size, sizeof gCurve));
        else if (kind == "PACK") {
            std::memcpy(gPacked, data.data(), std::min<u32>(size, sizeof gPacked));
            mixer::tables(64, gMine, gCurve, gPacked, gEcho), chipside::tables(64, gChips, gCurve, gPacked, gEcho);
            std::memcpy(word(GAME_CURVE), chipside::curve(), 512);
            u16 factors[32];
            chipside::packedFactors(factors);
            std::memcpy(word(GAME_PACKED), factors, sizeof factors);
        } else if (kind == "LEVL") { float v; std::memcpy(&v, data.data(), 4); mixer::level(v), chipside::level(v); }
        else if (kind == "MAIN" || kind == "ARAM") {
            u32 at;
            std::memcpy(&at, data.data(), 4);
            std::memcpy((kind == "MAIN" ? gMain.data() : gAram.data()) + at, data.data() + 4, size - 4);
        } else if (kind == "ECHO") {
            const Echo* now = reinterpret_cast<const Echo*>(data.data());
            for (unsigned i = 0; i < 4; ++i)
                if (std::memcmp(now + i, gEcho + i, sizeof(Echo))) {
                    if (u32(now[i].field_0x4)) std::memset(gMain.data() + u32(now[i].field_0x4), 0, u32(now[i].field_0x2) * 160);
                    gEcho[i] = now[i];
                }
            mixer::beginPart(), begun = true;
            if (!chipside::beginList(gList, GAME_LIST_WORDS, true)) return std::printf("part %u: the chip cannot do this\n", part), 1;
        } else if (kind == "VOIC") {
            u32 i;
            std::memcpy(&i, data.data(), 4);
            const u8 *now = data.data() + 4, *before = reinterpret_cast<const u8*>(&gTheirs[i]);
            const bool starts = u16(reinterpret_cast<const Voice*>(now)->field_0x8);
            for (Voice* v : {&gMine[i], &gChips[i]})
                for (unsigned b = 0; b < sizeof(Voice); ++b)
                    if (starts || now[b] != before[b]) reinterpret_cast<u8*>(v)[b] = now[b];
            if (seed) change(gMine[i], starts), gChips[i] = gMine[i];
            asked.push_back(i);
        } else if (kind == "DONE") {
            letGo();
            u32 i;
            std::memcpy(&i, data.data(), 4);
            std::memcpy(&gTheirs[i], data.data() + 4, sizeof(Voice));
            const Voice &a = gChips[i], &b = gMine[i];
            const auto check = [&](const char* name, long x, long y) {
                auto& n = fields[name];
                ++n.first;
                if (x != y && !n.second++) std::printf("part %u channel %u, kind %u: %s is %ld, shall be %ld\n", part, i, unsigned(u16(b.field_0x100)), name, x, y), good = false;
            };
            check("done", u16(a.field_0x2), u16(b.field_0x2));
            check("position", s16(a.field_0x60), s16(b.field_0x60));
            check("ring", u32(a.field_0x6c), u32(b.field_0x6c));
            check("rest", u32(a.field_0x74), u32(b.field_0x74));
            check("volume", s16(a.field_0x54), s16(b.field_0x54));
            for (unsigned w = 0; w < 6; ++w) check("way", u16((&a.field_0x10[0][0])[w * 4 + 2]), u16((&b.field_0x10[0][0])[w * 4 + 2]));
        } else if (kind == "HEAR" && begun) {
            letGo();
            s16 l[80], r[80];
            mixer::endPart(l, r);
            const unsigned words = chipside::endList(), n = u16(box[GAME_ASKED] + 1), slot = n % GAME_SLOTS;
            voices += gList[LIST_COUNT], mostVoices = std::max<unsigned>(mostVoices, gList[LIST_COUNT]);
            // Not always at the same place, as in the console
            const unsigned at = words + (part * 32 % 2048) <= GAME_LIST_WORDS ? part * 32 % 2048 : 0;
            std::memcpy(word(GAME_LIST + at), gList, words * 2);
            u16 echo[16];
            chipside::describeEcho(echo);
            std::memcpy(word(GAME_BOX + GAME_ECHO), echo, sizeof echo);
            box[GAME_STARTS + slot] = u16(at), box[GAME_ASKED] = u16(n);
            unsigned cycles = 0;
            while (box[GAME_DONE] != u16(n) && cycles < 4000000) chip.Run(200), cycles += 200;
            if (box[GAME_DONE] != u16(n)) return std::printf("part %u: no answer\n", part), 1;
            costs.push_back(cycles);
            const s16* got = reinterpret_cast<const s16*>(word(GAME_RESULTS + slot * 160));
            bool same = true;
            for (unsigned i = 0; i < 160; ++i) {
                const int want = i < 80 ? l[i] : r[i - 80], gap = std::abs(got[i] - want);
                if (gap > 1 && worst <= 1) std::printf("part %u: %s sample %u is %d, shall be %d (%u channels)\n", part, i < 80 ? "left" : "right", i % 80, got[i], want, gList[LIST_COUNT]);
                same &= !gap, worst = std::max<unsigned>(worst, gap), error += double(gap) * gap, power += double(want) * want;
            }
            different += !same, chipside::heard(0);
            ++part, begun = false;
        }
    }
    std::fclose(f);
    for (const auto& [name, n] : fields) std::printf("%-12s %u of %u different\n", name.c_str(), n.second, n.first);
    if (costs.empty()) return std::printf("nothing in it\n"), 1;
    const auto met = chipside::numbers();
    std::printf("met: kinds %x, buffers and effects %x\n", met.kinds, met.ways);
    std::sort(costs.begin(), costs.end());
    double sum = 0;
    for (const unsigned c : costs) sum += c;
    constexpr double kPartCycles = 134055928.0 * 80 / 32728;
    std::printf("parts %u, %u not the same to the last bit, most %u, noise %.1f dB under the sound, errors %u, reads outside %lu\n", part, different, worst,
                -10 * std::log10((error + 1e-9) / (power + 1)), unsigned(box[GAME_ERRORS]), gOutside);
    std::printf("channels %.1f, at most %u; the chip is busy for %.1f %% of the time, 99 of 100 parts below %.1f %%, at most %.1f %%\n", double(voices) / part, mostVoices, sum / part / kPartCycles * 100,
                costs[costs.size() * 99 / 100] / kPartCycles * 100, costs.back() / kPartCycles * 100);
    return !(good && !box[GAME_ERRORS] && !gOutside && error * 1e6 < power + 1e6);
}
