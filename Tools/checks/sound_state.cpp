// Does JAudio come to the same state as with the original's loops?
//
// The part of the sound that works out what each voice does (tracks, channels, oscillators) runs 400 times a second and
// was rearranged for the console's small cache: fields in another order, loops over the tracks and parameters there are,
// results that are kept while nothing moves. This program lets random music play: sequences of the commands the game's
// own music uses (tracks that open and close others, notes, bends, vibrato, filters, interrupts), the game's hand on the
// outer parameters and a chip that ends voices when it likes. After every part it adds up all fields by their names.
//
// Tools/checks/sound_state.py compiles it with the sources as they are and with those of an earlier commit and compares
// the sums. With a part's number as second argument it writes every field after that part.
#include "JSystem/JSystem.h"
#include "JSystem/JAudio/JASBankMgr.h"
#include "JSystem/JAudio/JASAudioThread.h"
#include "JSystem/JAudio/JASCalc.h"
#include "JSystem/JAudio/JASCallback.h"
#include "JSystem/JAudio/JASChannel.h"
#include "JSystem/JAudio/JASChannelMgr.h"
#include "JSystem/JAudio/JASChGlobal.h"
#include "JSystem/JAudio/JASDSPChannel.h"
#include "JSystem/JAudio/JASDSPInterface.h"
#include "JSystem/JAudio/JASDriverIF.h"
#include "JSystem/JAudio/JASDriverTables.h"
#include "JSystem/JAudio/JASRate.h"
#include "JSystem/JAudio/JASSystemHeap.h"
#include "JSystem/JAudio/JASTrack.h"
#include "JSystem/JKernel/JKRSolidHeap.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
using namespace JASystem;

// ---- What the sources ask of the machine ----
void* operator new(size_t size, JKRHeap*, int) { return std::calloc(1, (size + 63) & ~63); }
void* operator new[](size_t size, JKRHeap*, int) { return std::calloc(1, (size + 63) & ~63); }
JKRSolidHeap* JASDram;
extern "C" {
void OSPanic(const char* file, int line, const char*, ...) { std::fprintf(stderr, "stop: %s %d\n", file, line); std::abort(); }
void OSReport(const char*, ...) {}
OSTick OSGetTick() { static OSTick t; return t += 1000; }
BOOL OSDisableInterrupts() { return 1; }
BOOL OSRestoreInterrupts(BOOL) { return 1; }
void DCFlushRange(void*, u32) {}
void DCInvalidateRange(void*, u32) {}
void DCStoreRange(void*, u32) {}
void DCZeroRange(void* p, u32 n) { std::memset(p, 0, n); }
}
u32 JUTAssertion::getSDevice() { return 0; }
void JUTAssertion::showAssert(u32, const char*, int, const char* what) { std::fprintf(stderr, "assertion: %s\n", what); }
void JUTAssertion::setWarningMessage_f(u32, char*, int, const char*, ...) {}
vs32 JASystem::TAudioThread::snIntCount;
u32 JASystem::Kernel::toPhysical(const void*) { return 0; }
void DsetupTable(u32, u32, u32, u32, u32) {}
void DsetMixerLevel(f32) {}
void DsetDolbyDelay(u32, u16) {}

namespace {
unsigned gSeed = 1;
unsigned rnd(unsigned below) { gSeed = gSeed * 1664525u + 1013904223u; return (gSeed >> 8) % below; }
float unit() { return float(rnd(1025)) / 1024.0f; }
bool one(unsigned in) { return rnd(in) == 0; }

// ---- Instruments ----
struct Instrument { unsigned count; const TOscillator::Osc_* osc[4]; float volume, pitch, pan; };
std::vector<Instrument> gInstruments;
std::vector<Driver::Wave_*> gWaves;
u32 gLoaded = 1;
s16* table(bool ends) {
    s16* t = new s16[64]{};
    unsigned n = 0;
    for (unsigned steps = 1 + rnd(5); steps--;) {
        t[n++] = rnd(4), t[n++] = one(5) ? 0 : 1 + rnd(900), t[n++] = one(3) ? 32767 : rnd(32768);
    }
    const unsigned end = ends ? 15 : one(4) ? 13 : 14;
    t[n++] = end, t[n++] = 0, t[n++] = 0;
    if (end == 13) t[1] = 40, t[(n / 3 - 2) * 3 + 1] = 50; // A loop that takes time
    return t;
}
void instruments() {
    for (unsigned i = 0; i < 64; ++i) {
        Instrument in{};
        in.count = one(8) ? 0 : 1 + rnd(3);
        for (unsigned k = 0; k < in.count; ++k) {
            auto* o = new TOscillator::Osc_{};
            o->field_0x0 = k ? 1 + rnd(4) : 0;
            o->field_0x4 = one(3) ? 1.0f : 0.25f + unit();
            o->table = table(false), o->rel_table = one(6) ? o->table : one(6) ? nullptr : table(true);
            o->field_0x10 = k ? unit() * 0.2f : 1.0f, o->field_0x14 = k ? (o->field_0x0 == 1 ? 1.0f : 0.5f) : 0.0f;
            in.osc[k] = o;
        }
        in.volume = unit(), in.pitch = 0.5f + unit(), in.pan = unit();
        gInstruments.push_back(in);
        auto* w = new Driver::Wave_{};
        w->field_0x2 = 48 + rnd(24), w->field_0x10 = 64 * i, w->field_0x1c = 4000, w->field_0x24 = &gLoaded;
        gWaves.push_back(w);
    }
}
} // namespace

// As BankMgr::noteOn, with the instruments above in the place of the game's banks
u16 BankMgr::getPhysicalNumber(u16 n) { return n; }
TChannel* BankMgr::noteOn(TChannelMgr* mgr, int, int program, u8 key, u8 velocity, u32 length) {
    const Instrument& in = gInstruments[(program + key) % gInstruments.size()];
    TChannel* c = mgr->getLogicalChannel((program & 63) << 8 | key >> 4);
    if (!c) return nullptr;
    c->field_0x10 = gWaves[(program * 7 + key) % gWaves.size()];
    c->field_0x14 = 0x1000 + key * 64, c->field_0xc = 0, c->field_0x0 = velocity, c->field_0x1 = key;
    c->field_0x50 = in.pitch, c->field_0x54 = in.volume;
    c->field_0x58 = in.pitch * Driver::C5BASE_PITCHTABLE[key & 127];
    c->field_0x5c = velocity / 127.0f;
    c->field_0x5c = c->field_0x54 * (c->field_0x5c * c->field_0x5c);
    c->field_0x6c[1].mSound = in.pan, c->field_0x6c[2].mSound = in.pan * 0.3f, c->field_0x6c[3].mSound = 0.0f;
    c->field_0x6c[1].mEffect = 0.5f, c->field_0x6c[2].mEffect = 0.0f, c->field_0x6c[3].mEffect = 0.0f;
    c->field_0x94 = c->field_0x98 = 1.0f;
    for (unsigned i = 0; i < in.count; ++i) c->setOscInit(i, in.osc[i]);
    c->directReleaseOsc(0, one(3) ? rnd(200) : 0);
    return c->play(length) ? c : nullptr;
}
void BankMgr::gateOn(TChannel* c, u8 key, u8 velocity, u32 length) {
    if (c->field_0x30 != -1) return;
    c->field_0x34 = c->field_0x30 = length;
    c->field_0x0 = velocity, c->field_0x1 = key;
    c->field_0x58 = c->field_0x50 * Driver::C5BASE_PITCHTABLE[key & 127];
}

namespace {
// ---- Music ----
std::vector<u8> gMusic;
std::vector<u32> gSegments[4], gHandlers;
void b8(unsigned v) { gMusic.push_back(v); }
void b16(unsigned v) { b8(v >> 8 & 255), b8(v & 255); }
void b24(unsigned v) { b8(v >> 16 & 255), b16(v & 65535); }
void command(unsigned level) {
    switch (rnd(34)) {
    case 0: case 1: case 2: case 3: case 4: case 5:     // A note that goes on until it is told
        b8(24 + rnd(80)), b8(1 + rnd(7) | (one(12) ? 0x40 : 0)), b8(rnd(128));
        break;
    case 6: case 7: case 8: {                           // A note with its length, which the track waits for
        const unsigned bytes = 1 + rnd(2);
        b8(24 + rnd(80)), b8(bytes << 3 | rnd(4) << 5), b8(rnd(128)), b8(40 + rnd(60));
        if (bytes == 2) b16(1 + rnd(300)); else b8(1 + rnd(60));
        break;
    }
    case 9: case 10: b8(0x81 + rnd(7)); break;
    case 11: b8(0x89 + rnd(7)), b8(rnd(256)); break;
    case 12: case 13: case 14: case 15: case 16: {      // A parameter, at once or on its way
        const unsigned index = one(5) ? 6 + rnd(6) : one(5) ? 12 + rnd(6) : rnd(6);
        const unsigned kind = 1 + rnd(3), time = one(3) ? 0 : 2 + rnd(2);
        b8(0x90 | kind << 2 | time), b8(index);
        unsigned v = index == 1 ? unsigned(int(rnd(40000)) - 20000) : index >= 6 && index < 12 ? 8000 + rnd(24000) : rnd(32768);
        if (index == 17) v = rnd(2000);
        if (kind == 3) b16(v & 65535); else b8(kind == 1 ? rnd(256) : v >> 8 & 127);
        if (time == 2) b8(rnd(120)); else if (time == 3) b16(rnd(800));
        break;
    }
    case 17: b8(0xE5), b8(one(2) ? 0 : rnd(256)); break;
    case 18: b8(0xF4), b8(rnd(256)); break;
    case 19: b8(0xEC); for (int i = 0; i < 4; ++i) b16(rnd(65536)); break;
    case 20: b8(0xF1), b8(rnd(128)); break;
    case 21: b8(0xEB); for (int i = 0; i < 5; ++i) b8(1 + rnd(100)); break;
    case 22: b8(0xEF); for (int i = 0; i < 3; ++i) b8(rnd(7) << 5 | rnd(27)); break;
    case 23: b8(0xF0), b8(rnd(2) << 4 | (one(2) ? 15 : one(2) ? 8 : 0)); break;
    case 24: b8(0xF3), b8(rnd(2)); break;
    case 25: b8(0xD9), b8(rnd(8)); break;
    case 26: if (level < 3) b8(0xDA), b8(rnd(4)); break;
    case 27: b8(0xD8); for (int i = 0; i < 5; ++i) b16(i == 3 ? 20000 : i == 4 ? rnd(300) : 1 + rnd(200)); break;
    case 28: b8(0xDC), b16(one(2) ? 2 : rnd(65536)); break;
    case 29: b8(0xDF), b8(rnd(2) ? 6 : rnd(8)), b24(gHandlers[rnd(gHandlers.size())]); break;
    case 30: b8(0xE4), b8(rnd(4)), b16(1 + rnd(60)); break;
    case 31: b8(one(3) ? 0xE1 : one(2) ? 0xE2 : 0xE0); if (gMusic.back() == 0xE0) b8(rnd(8)); break;
    case 32: b8(0xFD), b16(60 + rnd(200)); break;
    case 33: b8(0xDE), b8(rnd(128)); break;
    }
}
void compose() {
    b8(0xFF);
    for (int n = 0; n < 12; ++n) {
        gHandlers.push_back(gMusic.size());
        const unsigned kind = rnd(3);
        if (kind) b8(0x90 | 3 << 2 | 2), b8(rnd(4)), b16(rnd(20000)), b8(rnd(40));
        if (kind == 2) b8(24 + rnd(80)), b8(1 + rnd(7)), b8(rnd(128));
        b8(0xE3);
    }
    for (int level = 3; level >= 0; --level)
        for (int n = 0; n < (level ? 14 : 1); ++n) {
            const u32 at = gMusic.size();
            gSegments[level].push_back(at);
            for (int i = 0, m = level ? 6 + rnd(24) : 60; i < m; ++i) {
                if (level < 3 && one(level ? 5 : 3))
                    b8(0xC1), b8(rnd(level == 0 ? 7 : 4) | (one(3) ? 0x40 : 0) | (one(4) ? 0x80 : 0) | (one(12) ? 0x20 : 0)),
                        b24(gSegments[level + 1][rnd(gSegments[level + 1].size())]);
                else if (level == 2 && one(12)) b8(0xC2), b8(4 + rnd(4)), b24(gSegments[3][rnd(gSegments[3].size())]);
                command(level);
                if (one(3)) b8(0x80), b8(1 + rnd(40));
                else if (one(12)) b8(0x88), b16(1 + rnd(400));
            }
            b8(0x80), b8(1 + rnd(30));                  // Never round without a wait
            if (level && one(3)) b8(0xFF);
            else b8(0xC8), b8(0), b24(at);
        }
    gMusic.resize(gMusic.size() + 64);
}

// ---- The sum ----
u64 gSum;
bool gWrite;
const char* gWho = "";
int gWhich;
void field(const char* name, u64 v) {
    gSum = (gSum ^ v) * 1099511628211ull;
    gSum ^= gSum >> 29;
    if (gWrite) std::printf("%s %d %s %llx\n", gWho, gWhich, name, (unsigned long long)v);
}
void field(const char* name, float v) { u32 b; std::memcpy(&b, &v, 4), field(name, u64(b)); }
void field(const char* name, int v) { field(name, u64(u32(v))); }
#define F(x) add(#x, x)
template<class T> void add(const char* name, const T& v) {
    if constexpr (std::is_same_v<T, float>) field(name, v);
    else if constexpr (std::is_array_v<T>) for (const auto& e : v) add(name, e);
    else field(name, u64(u32(v)));
}
int number(const TChannel* c) { return c ? int(c - TGlobalChannel::getChannelHandle(0)) : -1; }

void channels() {
    for (int i = 0; i < 256; ++i) {
        TChannel& c = *TGlobalChannel::getChannelHandle(i);
        gWho = "channel", gWhich = i;
        F(c.field_0x0), F(c.field_0x1), F(c.mPauseFlag), F(c.field_0x3), F(c.field_0xc), F(c.field_0x14), F(c.field_0x18), F(c.field_0x1c);
        field("dsp", c.field_0x20 ? c.field_0x20->getNumber() : -1), field("next", number(c.mNext));
        field("calls", int(!!c.field_0x28) | int(!!c.field_0x2c) << 1);
        F(c.field_0x30), F(c.field_0x34), F(c.field_0x48), F(c.field_0x4c), F(c.field_0x50), F(c.field_0x54), F(c.field_0x58), F(c.field_0x5c);
        F(c.mCalcTypes);
        for (auto& m : c.field_0x6c) F(m.mSound), F(m.mEffect), F(m.mChannel);
        F(c.field_0x94), F(c.field_0x98), F(c.field_0x9c), F(c.mPitch), F(c.field_0xa2), F(c.field_0xa8), F(c.field_0xac);
        for (auto& m : c.mMixConfigs) F(m.mWhole);
        F(c.field_0xbc), F(c.field_0xc8), F(c.field_0xcc), F(c.field_0xd0), F(c.field_0xd4), F(c.mSkipSamples);
        for (auto* o : c.osc) {
            field("osc", int(!!o->mOsc)), F(o->mState), F(o->field_0x5), F(o->field_0x6), F(o->mReleaseRate), F(o->mPhase);
            F(o->mTargetPhase), F(o->mPhaseChangeRate), F(o->mDirectRelease), F(o->mInitialReleaseRate);
        }
    }
    for (int i = 0; i < 64; ++i) {
        TDSPChannel& d = TDSPChannel::DSPCH[i];
        gWho = "chip", gWhich = i;
        F(d.mStatus), F(d.mPriority), F(d.mPriorityTime), F(d.mCBInterval), field("call", int(!!d.mCallback));
        const u16* raw = reinterpret_cast<const u16*>(d.field_0xc);
        for (unsigned k = 0; k < sizeof(*d.field_0xc) / 2; ++k) F(raw[k]);
    }
}
void manager(TChannelMgr& m) {
    F(m.mManagedChannels), F(m.field_0x4), field("a", number(m.field_0x8)), field("b", number(m.field_0xc)), field("c", number(m.field_0x10));
    field("d", number(m.field_0x14)), F(m.field_0x18), F(m.field_0x1c), F(m.field_0x20), F(m.field_0x24), F(m.field_0x28), F(m.field_0x2c);
    F(m.field_0x3c), F(m.field_0x4c), F(m.field_0x4e), F(m.field_0x5a), F(m.field_0x60), F(m.field_0x61), F(m.mCalcTypes), F(m.field_0x68);
    F(m.field_0x6c), F(m.field_0x70);
}
int gTracks;
std::vector<TTrack*> gAll;
void track(TTrack& t, int depth) {
    gAll.push_back(&t);
    gWho = "track", gWhich = gTracks++;
    const auto at = [](const u8* p) { return p ? u32(p - gMusic.data()) : ~0u; };
    field("raw", int(at(t.mSeqCtrl.mRawFilePtr))), field("now", int(at(t.mSeqCtrl.mCurrentFilePtr))), field("before", int(at(t.mSeqCtrl.mPreviousFilePtr)));
    F(t.mSeqCtrl.mWaitTimer), F(t.mSeqCtrl.mLoopIndex), F(t.mSeqCtrl.field_0x40), F(t.mSeqCtrl.mLoopTimers);
    auto& i = t.mIntrMgr;
    F(i.field_0x0), F(i.field_0x1), F(i.field_0x2), F(i.field_0x3), F(i.field_0x4), F(i.field_0x8);
    for (auto* c : t.mNoteMgr.field_0x0) field("note", number(c));
    F(t.mNoteMgr.field_0x20), F(t.mNoteMgr.mBaseTime), F(t.mNoteMgr.mConnectCase), F(t.mNoteMgr.mLastNote), F(t.mNoteMgr.mBeforeTieMode);
    F(t.mVibrate.field_0x0), F(t.mVibrate.mDepth), F(t.mVibrate.mPitch);
    manager(t.mChannelUpdater);
    for (auto& m : t.mTimedParam.mMoveParams) F(m.mCurrentValue), F(m.mTargetValue), F(m.mMoveTime), F(m.mMoveAmount);
    F(t.mRegisterParam.field_0x0), F(t.mRegisterParam.field_0xc), F(t.mRegisterParam.field_0xe), F(t.mRegisterParam.mPanPower), F(t.mRegisterParam.field_0x1a);
    for (auto& o : t.field_0x2cc) F(o.field_0x0), F(o.field_0x4), F(o.field_0x10), F(o.field_0x14);
    F(t.mOscRoute), F(t.field_0x304), F(t.field_0x364), F(t.field_0x368), F(t.mRoute), F(t.mUpdateFlags), F(t.field_0x374), F(t.field_0x376);
    F(t.field_0x378), F(t.mTranspose), F(t.field_0x37b), F(t.mPauseStatus), F(t.mVolumeMode), F(t.field_0x37e), F(t.mCalcTypes), F(t.mParentCalcTypes);
    F(t.mIsPaused), F(t.field_0x386), F(t.field_0x387), F(t.field_0x388), F(t.field_0x389);
    if (auto* o = t.mOuterParam) F(o->field_0x0), F(o->field_0x2), F(o->mVolume), F(o->mPitch), F(o->mFxmix), F(o->mDolby), F(o->mPan), F(o->mTempo), F(o->field_0x1c);
    for (int k = 0; k < 16; ++k) {
        gWho = "track", gWhich = gTracks - 1;
        field("child", int(!!t.mChildren[k]));
        if (t.mChildren[k]) track(*t.mChildren[k], depth + 1);
    }
}

// The game's hand between two parts
void touch(TTrack& root) {
    TTrack& t = *gAll[rnd(gAll.size())];
    if (auto* o = t.getOuterParam()) switch (rnd(8)) {
        case 0: o->onSwitch(1 << rnd(5)); break;
        case 1: o->setParam(1, unit()); break;
        case 2: o->setParam(2, 0.5f + unit()); break;
        case 3: o->setParam(8, unit()); break;
        case 4: o->setParam(4, unit()); break;
        case 5: o->setParam(16, unit()); break;
        case 6: { s16 taps[8]; for (s16& x : taps) x = rnd(65536); if (one(4)) o->setFirFilter(taps); break; }
        case 7: if (one(8)) o->setOuterSwitch(rnd(256) & ~0x40); break;
    }
    if (one(40)) t.muteTrack(one(2));
    if (one(60)) t.pause(one(2), one(2));
    if (one(10)) t.mRegisterParam.field_0xe = rnd(13);
    if (one(10)) t.mRegisterParam.field_0x0[3] = rnd(3);
    if (one(30)) t.setInterrupt(rnd(8));
    if (one(30)) root.setTempo(80 + rnd(150));
    if (one(50)) t.connectBus(rnd(6), one(3) ? 0 : (1 + rnd(11)) << 8 | (one(2) ? 0x52 : one(2) ? 0x13 : 0x70));
    if (one(400)) Driver::setOutputMode(rnd(3));
    if (one(400)) Driver::setMixerLevel(0.3f + unit(), 1.0f);
    if (one(300)) gLoaded = 1;
}
} // namespace

// The chip: volumes arrive where they were sent, voices that are asked to stop fade, some end by themselves
void DSPReleaseHalt2(u32 group) {
    for (u32 i = group * 16; i < group * 16 + 16; ++i) {
        auto& v = *TDSPChannel::DSPCH[i].field_0xc;
        if (!u16(v.field_0x0) || u16(v.field_0x2)) continue;
        bool silent = true;
        for (unsigned k = 0; k < 6; ++k) {
            auto* way = &v.field_0x10[0][0] + k * 4;
            if (v.field_0x10a) way[1] = u16(s16(u16(way[2])) / 2);
            silent &= !u16(way[1]);
            way[2] = u16(way[1]);
        }
        if ((v.field_0x10a && silent) || one(3000)) v.field_0x2 = 1;
    }
}
void DSPReleaseHalt() {}

int main(int argc, char** argv) {
    gSeed = argc > 1 ? std::atoi(argv[1]) : 1;
    const int wanted = argc > 2 ? std::atoi(argv[2]) : -1;
    Calc::initSinfT();
    Kernel::resetCallback();
    instruments(), compose();
    Driver::init();
    TTrack::newMemPool(256);
    static TTrack root;
    static TTrack::TOuterParam outer;
    root.assignExtBuffer(&outer);
    root.setSeqData(gMusic.data(), 0, 0);
    root.mSeqCtrl.jump(gSegments[0][0]);
    TGlobalChannel::alloc(&root.mChannelUpdater, 64);
    root.startSeq();
    unsigned most = 0, voices = 0;
    for (int part = 0; part < 6000; ++part) {
        TDSPChannel::updateAll();
        Kernel::aiCallback();
        gSum = 14695981039346656037ull, gTracks = 0, gAll.clear(), gWrite = part == wanted;
        channels(), track(root, 0);
        if (wanted < 0) std::printf("%d %016llx\n", part, (unsigned long long)gSum);
        else if (part == wanted) return 0;
        most = std::max(most, unsigned(gAll.size()));
        for (int i = 0; i < 64; ++i) voices += TDSPChannel::DSPCH[i].getStatus() == 0;
        for (int n = rnd(4); n--;) touch(root);
    }
    std::fprintf(stderr, "seed %s: at most %u tracks, on average %.1f voices\n", argc > 1 ? argv[1] : "1", most, voices / 6000.0);
}
