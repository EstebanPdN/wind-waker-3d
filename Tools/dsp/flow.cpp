// The way of the sound to the chip and back with real threads (port/chip_queue.hpp): one writes the parts as the game
// does, one fetches them as the console's does, one is the chip in Teakra. The frames have to be the port's mixer's.
//
//   Tools/dsp/flow.sh [seconds] [seed] [again|resume]
#include "port/chip_queue.hpp"
#include "port/host.hpp"
#undef WW_PORT_MIXER_HPP
#define mixer straight                           // mixer.cpp a second time: what it shall be
#include "port/mixer.hpp"
#undef mixer
#include "../../Source/dsp/random_channels.hpp"
#include "JSystem/JAudio/JASDriverTables.h"
#include "load.hpp"
#include "../../Source/dsp/shared_mem.h"

#include <teakra/teakra.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

using Voice = JASystem::DSPInterface::DSPBuffer;
using Echo = JASystem::DSPInterface::FXBuffer;
using namespace std::chrono_literals;

namespace {
constexpr unsigned kSounds = 0x20000000, kAram = 1 << 20, kParts = 7;
std::vector<u8> gMain(1 << 20), gAram(kAram), gChipMemory(Teakra::DspMemorySize);
Voice gMine[64], gWant[64];
Echo gEcho[4];
std::atomic<unsigned long> gOutside{};
std::atomic<bool> gEnd{}, gAgain{};

struct Event {
    std::mutex m;
    std::condition_variable c;
    bool set = false;
    void signal() { { std::lock_guard l(m); set = true; } c.notify_one(); }
    bool wait(std::chrono::milliseconds most) {
        std::unique_lock l(m);
        const bool was = c.wait_for(l, most, [&] { return set; });
        set = false;
        return was;
    }
} gAnswer;
struct Messages {
    std::mutex m;
    std::condition_variable c;
    unsigned n = 0;
    void send() { { std::lock_guard l(m); ++n; } c.notify_one(); }
    bool take(std::chrono::seconds most) {
        std::unique_lock l(m);
        if (!c.wait_for(l, most, [&] { return n; })) return false;
        --n;
        return true;
    }
} gMail;
std::mutex gLock;
mixer::ChipQueue gQueue;

u32 inside(u32 at) {
    if (at - kSounds < kAram) return at - kSounds;
    ++gOutside;
    return 0;
}

// Exercise the audio service too. The game mailbox can become ready even if
// the audio pipe never answers, in which case ndspInit would still be waiting.
bool startAudio(Teakra::Teakra& t) {
    const auto receive = [&](u8 port, u16 expected) {
        for (int i = 0; i < 10000 && !t.RecvDataIsReady(port); ++i) t.Run(400);
        if (!t.RecvDataIsReady(port)) return false;
        return t.RecvData(port) == expected;
    };
    for (u8 port = 0; port < 3; ++port) if (!receive(port, 1)) return false;
    if (!receive(2, 0x800)) return false;
    constexpr u16 request = 0x800 + 5 * 5, reply = 0x800 + 4 * 5;
    const u16 input = t.DataRead(request), output = t.DataRead(reply);
    if (input != 0x9a0 || output != 0x980 || !t.SendDataIsEmpty(2)) return false;
    t.DataWrite(input, 0);
    t.DataWrite(input + 1, 0);
    t.DataWrite(request + 3, 4);
    t.SendData(2, 5);
    t.SetSemaphore(0x4000);
    if (!receive(2, 5) || !receive(2, 4)) return false;
    constexpr u16 table[] = SHM_STRUCT_TABLE;
    if (t.DataRead(output) != SHM_NUM_STRUCTS || t.DataRead(reply + 3) != 2 * (1 + SHM_NUM_STRUCTS)) return false;
    for (unsigned i = 0; i < SHM_NUM_STRUCTS; ++i)
        if (t.DataRead(output + 1 + i) != table[i]) return false;
    t.DataWrite(reply + 2, t.DataRead(reply + 3));
    return true;
}

std::atomic<bool> gReady{};
void chip(const char* program) {
    std::unique_ptr<Teakra::Teakra> t;
    const auto start = [&] {
        t.reset();
        std::fill(gChipMemory.begin(), gChipMemory.end(), 0);
        if (!load(program, gChipMemory.data())) std::abort();
        t = std::make_unique<Teakra::Teakra>(Teakra::UserConfig{gChipMemory.data()});
        Teakra::AHBMCallback memory;
        memory.read8 = [](u32 a) { return gAram[inside(a)]; };
        memory.read16 = [](u32 a) { u16 v; std::memcpy(&v, &gAram[inside(a)], 2); return v; };
        memory.read32 = [](u32 a) { u32 v; std::memcpy(&v, &gAram[inside(a)], 4); return v; };
        memory.write8 = [](u32, u8) { ++gOutside; };
        memory.write16 = [](u32, u16) { ++gOutside; };
        memory.write32 = [](u32, u32) { ++gOutside; };
        t->SetAHBMCallback(memory);
        t->SetAudioCallback([](std::array<std::int16_t, 2>) {});
        if (!startAudio(*t)) {
            std::fprintf(stderr, "Audio service did not complete its startup handshake\n");
            gEnd = true;
        } else gReady = true;
    };
    start();
    while (!gEnd) {
        if (gAgain.exchange(false)) start();
        t->Run(400);
        for (u8 n = 0; n < 3; ++n)
            if (t->RecvDataIsReady(n) && t->RecvData(n) == 8 && n == 2) gAnswer.signal();
    }
}

void fetch(volatile u16* box) {
    while (!gEnd) {
        const bool told = gAnswer.wait(100ms);
        unsigned messages;
        {
            std::lock_guard l(gLock);
            messages = gQueue.fetch(!told, [&] { return gQueue.setUp(box); });
        }
        while (messages--) gMail.send();
    }
}

void begin(Voice& v) {
    v = {};
    v.field_0x0 = 1, v.field_0x8 = 1, v.field_0x4 = u16(2048 + dice(4096)), v.field_0x100 = 9, v.field_0x64 = 16;
    const u32 length = 600 + dice(20000);
    v.field_0x118 = dice((kAram - 0x8000) / 9) * 9, v.field_0x114 = length;
    v.field_0x102 = u16(dice(2)), v.field_0x110 = dice(length - 100);
    v.field_0x120[0] = 0x7FFF, v.field_0x148[0] = 0x7FFF;
    BE(u16)* const way = &v.field_0x10[0][0];
    way[0] = 0x0D00, way[1] = way[2] = u16(dice(3000)), way[4] = 0x0D60, way[5] = way[6] = u16(dice(3000));
}
} // namespace

namespace mixer { u8* mainMemory = gMain.data(); }
namespace straight { u8* mainMemory = gMain.data(); }
namespace os { unsigned char* aram(std::uint32_t at) { return gAram.data() + at % kAram; } }

int main(int argc, char** argv) {
    const unsigned seconds = argc > 2 ? std::atoi(argv[2]) : 20;
    gRandom = argc > 3 ? std::atoi(argv[3]) * 7919 : 1;
    const bool resume = argc > 4 && !std::strcmp(argv[4], "resume");
    const bool again = argc > 4 && !std::strcmp(argv[4], "again"); // abrupt reset, no checkpoint
    unsigned restarts = 0;
    for (u8& b : gAram) b = u8(dice(256));
    unsigned at = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned blocks = i < 2 ? 32 : 56;
        gEcho[i].field_0x0 = 1, gEcho[i].field_0x2 = s16(blocks), gEcho[i].field_0x4 = 0x1000 + at * 160;
        gEcho[i].field_0x8 = s16(i & 1 ? 0x0D60 : 0x0D00), gEcho[i].field_0xa = i < 2 ? 8192 : 16384, gEcho[i].field_0x10[6] = i < 2 ? 16383 : 22528;
        at += blocks;
    }
    const auto *const curve = reinterpret_cast<const s16*>(JASystem::DSPInterface::DSPRES_FILTER), *const packed = reinterpret_cast<const s16*>(JASystem::DSPInterface::DSPADPCM_FILTER);
    mixer::tables(64, gMine, curve, packed, gEcho), straight::tables(64, gWant, curve, packed, gEcho);
    mixer::level(5.999f), straight::level(5.999f);
    auto* const box = reinterpret_cast<volatile u16*>(gChipMemory.data() + 0x40000) + GAME_BOX;
    std::thread teak(chip, argv[1]);
    while (!gReady && !gEnd) std::this_thread::sleep_for(1ms);
    if (gEnd || !gQueue.setUp(box)) {
        gEnd = true;
        teak.join();
        return std::printf("no program\n"), 1;
    }
    gQueue.on = true;
    std::thread fetcher(fetch, box);

    static s16 left[3][kParts * 80], right[3][kParts * 80], wantLeft[kParts * 80], wantRight[kParts * 80];
    unsigned frames = 0, different = 0, waited = 0;
    bool good = true;
    const auto begun = std::chrono::steady_clock::now();
    while (good && std::chrono::steady_clock::now() - begun < std::chrono::seconds(seconds)) {
        s16 *const l = left[frames % 3], *const r = right[frames % 3];
        const unsigned channels = 1 + dice(60);
        for (unsigned part = 0; part < kParts && good; ++part) {
            for (unsigned i = 0; i < channels; ++i) {
                const bool starts = !u16(gWant[i].field_0x0) || u16(gWant[i].field_0x2);
                if (starts) begin(gWant[i]);
                change(gWant[i], starts), gMine[i] = gWant[i];
            }
            straight::beginPart(), straight::mix(0, 64), straight::endPart(wantLeft + part * 80, wantRight + part * 80);
            if (!mixer::beginList(gQueue.list, gQueue.kRoom, true)) return std::printf("a form the chip has not learned\n"), 1;
            for (unsigned g = 0; g < 4; ++g) mixer::describe(g * 16, 16, kSounds);
            bool due;
            {
                std::lock_guard k(gLock);
                due = gQueue.post(mixer::endList(), l + part * 80, r + part * 80, part + 1 == kParts);
            }
            if (due) gMail.send();
            else gAnswer.signal(), ++waited;
            if (!gMail.take(3s)) good = false, std::printf("frame %u part %u: no message; asked %u, done %u, idle %d, on %d\n", frames, part, gQueue.asked(), gQueue.done(), gQueue.idle(), bool(gQueue.on));
        }
        const bool same = !std::memcmp(l, wantLeft, sizeof wantLeft) && !std::memcmp(r, wantRight, sizeof wantRight);
        if (!same && !different++ && !again) std::printf("frame %u is different\n", frames);
        ++frames;
        if (!dice(20)) std::this_thread::sleep_for(std::chrono::microseconds(dice(30000)));
        if (again && !dice(200)) gAgain = true;
        if (resume && good && frames % 64 == 0) {
            // No writes during a controlled sleep. Restart the actual DSP program
            // and require the next samples to match the uninterrupted reference.
            std::lock_guard lock(gLock);
            mixer::ChipQueue::History history;
            if (!(good = gQueue.saveHistory(history))) break;
            gReady = false;
            gAgain = true;
            const auto until = std::chrono::steady_clock::now() + 3s;
            while (!gReady && !gEnd && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(1ms);
            good = gReady && gQueue.setUp(box) && gQueue.restoreHistory(history);
            if (good) ++restarts;
        }
    }
    gEnd = true;
    fetcher.join(), teak.join();
    std::printf("%u frames, %u different, %u messages through the fetcher, %u parts lost, %u errors, reads outside %lu, chip %s\n", frames, different, waited, gQueue.lost, gQueue.errors, gOutside.load(), gQueue.on ? "on" : "off");
    if (resume) std::printf("%u controlled restarts\n", restarts);
    return !(good && gReady && (again || (!different && !gQueue.lost)) &&
             (!resume || restarts) && !gQueue.errors && !gOutside && gQueue.on);
}
