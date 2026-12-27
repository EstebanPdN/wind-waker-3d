#include "video.hpp"

#include "render/render.hpp"
#include "render/audit.hpp"

#include <3ds.h>
#include <algorithm>
#include <atomic>

extern "C" u32 __ctru_linear_heap, __ctru_linear_heap_size;

namespace render {
namespace {

struct Range { u32 at, end; };

// Memory with files in it, in the order of its places, and what is no longer so since the last picture. The game's
// threads write here, the painter reads.
LightLock gLock = 1;
Range gFiles[512];
unsigned gFileCount;
Range gGone[256];
unsigned gGoneCount;
bool gAllGone;
constexpr unsigned kImages = 1, kMeshes = 2, kPaced = 4;
std::atomic<unsigned> gRequested{kImages | kMeshes};
unsigned gUsed = kImages | kMeshes; // Latched by the builder for one whole picture

void gone(Range r) {
    if (gGoneCount < std::size(gGone)) gGone[gGoneCount++] = r;
    else gAllGone = true;
}

// Locked. The first one that ends behind `at`.
unsigned firstBehind(u32 at) { return unsigned(std::upper_bound(gFiles, gFiles + gFileCount, at, [](u32 a, const Range& r) { return a < r.end; }) - gFiles); }

// Locked. Files that lie, even in part, in what is given to somebody else are gone.
void forget(Range r) {
    const unsigned first = firstBehind(r.at);
    unsigned last = first;
    while (last < gFileCount && gFiles[last].at < r.end) gone(gFiles[last++]);
    if (last == first) return;
    std::copy(gFiles + last, gFiles + gFileCount, gFiles + first);
    gFileCount -= last - first;
}

bool holdsFile(u32 at, u32 end) {
    LightLock_Lock(&gLock);
    const unsigned n = firstBehind(at);
    const bool holds = n < gFileCount && gFiles[n].at <= at && end <= gFiles[n].end;
    LightLock_Unlock(&gLock);
    return holds;
}

} // namespace

void fileLoaded(const void* at, std::size_t size) {
    if (!size || u32(at) - __ctru_linear_heap >= __ctru_linear_heap_size) return; // The GPU cannot see it
    const Range r{u32(at), u32(at) + u32(size)};
    LightLock_Lock(&gLock);
    // A file read in pieces: they join.
    forget(r);
    unsigned n = firstBehind(r.at);
    if (n && gFiles[n - 1].end == r.at) gFiles[n - 1].end = r.end;
    else if (gFileCount < std::size(gFiles)) {
        std::copy_backward(gFiles + n, gFiles + gFileCount, gFiles + gFileCount + 1);
        gFiles[n] = r;
        ++gFileCount;
    }
    LightLock_Unlock(&gLock);
}

void fileChanged(const void* at, std::size_t size) {
    GSPGPU_FlushDataCache(at, u32(size));
    LightLock_Lock(&gLock);
    gone({u32(at), u32(at) + u32(size)});
    LightLock_Unlock(&gLock);
}

void memoryTaken(const void* at, std::size_t size) {
    const Range r{u32(at), u32(at) + u32(size)};
    LightLock_Lock(&gLock);
    if (gFileCount && r.at < gFiles[gFileCount - 1].end && r.end > gFiles[0].at) forget(r);
    LightLock_Unlock(&gLock);
}

void useVideoMemory(bool images, bool meshes) { gRequested = (images ? kImages : 0) | (meshes ? kMeshes : 0); }
void paceVideoUploads() { gRequested = kImages | kMeshes | kPaced; }

void VideoMemory::start() {
    // What is left lies in two banks, and in each possibly in more than one part.
    for (void*& p : piece_) {
        u32 bytes = 0;
        for (u32 want = 3 * 1024 * 1024; want >= 64 * 1024 && !p; want -= 32 * 1024)
            if ((p = vramAlloc(want))) bytes = want;
        if (!p) break;
        give(osConvertVirtToPhys(p), bytes);
    }
    copies_.reserve(kSlots / 2);
}

void VideoMemory::stop() {
    for (void*& p : piece_)
        if (p) vramFree(p), p = nullptr;
    gaps_.clear();
    copies_.clear();
    rebuild();
}

void VideoMemory::give(u32 at, u32 bytes) {
    numbers_.freeBytes += bytes;
    auto next = std::lower_bound(gaps_.begin(), gaps_.end(), at, [](const Gap& g, u32 a) { return g.at < a; });
    if (next != gaps_.begin() && (next - 1)->at + (next - 1)->bytes == at) {
        --next;
        next->bytes += bytes;
    } else next = gaps_.insert(next, {at, bytes});
    if (next + 1 != gaps_.end() && next->at + next->bytes == (next + 1)->at) {
        next->bytes += (next + 1)->bytes;
        gaps_.erase(next + 1);
    }
}

u32 VideoMemory::take(u32 bytes) {
    for (auto g = gaps_.begin(); g != gaps_.end(); ++g) {
        if (g->bytes < bytes) continue;
        const u32 at = g->at;
        g->at += bytes, g->bytes -= bytes;
        if (!g->bytes) gaps_.erase(g);
        numbers_.freeBytes -= bytes;
        return at;
    }
    return 0;
}

u32 VideoMemory::aside(u32 bytes) {
    constexpr u32 kSecondBank = 0x18300000; // What is drawn into lies in one of the two
    const auto find = [&]() -> u32 {
        for (const Gap& g : gaps_) {
            const u32 at = g.at < kSecondBank && g.at + bytes > kSecondBank ? kSecondBank : g.at;
            if (at + bytes > g.at + g.bytes) continue;
            const Gap whole = g;
            gaps_.erase(gaps_.begin() + (&g - gaps_.data()));
            numbers_.freeBytes -= whole.bytes;
            if (at > whole.at) give(whole.at, at - whole.at);
            if (const u32 end = at + bytes; end < whole.at + whole.bytes) give(end, whole.at + whole.bytes - end);
            return at;
        }
        return 0;
    };
    u32 at = find();
    if (!at) {
        // The lists that still read these copies are done before the new place is drawn into: both wait in one line.
        drop([](const Copy&) { return true; });
        at = find();
    }
    return at;
}

static unsigned slotOf(u32 from) { return (from >> 4) * 2654435761u >> 21; } // 11 bits: kSlots

VideoMemory::Copy* VideoMemory::find(u32 from) {
    for (unsigned s = slotOf(from);; s = (s + 1) % kSlots) {
        const unsigned n = slot_[s];
        if (!n) return nullptr;
        if (copies_[n - 1].from == from) return &copies_[n - 1];
    }
}
void VideoMemory::remember(unsigned copy) {
    unsigned s = slotOf(copies_[copy].from);
    while (slot_[s]) s = (s + 1) % kSlots;
    slot_[s] = std::uint16_t(copy + 1);
}
void VideoMemory::rebuild() {
    std::fill(std::begin(slot_), std::end(slot_), 0);
    numbers_.images = numbers_.meshes = numbers_.imageBytes = numbers_.meshBytes = 0;
    for (unsigned i = 0; i < copies_.size(); ++i) {
        remember(i);
        ++(copies_[i].mesh ? numbers_.meshes : numbers_.images);
        (copies_[i].mesh ? numbers_.meshBytes : numbers_.imageBytes) += copies_[i].room;
    }
}
template <class F> void VideoMemory::drop(F&& which) {
    std::size_t kept = 0;
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        if (which(copies_[i])) give(copies_[i].to, copies_[i].room);
        else copies_[kept++] = copies_[i];
    }
    if (kept == copies_.size()) return;
    copies_.resize(kept);
    rebuild();
}

void VideoMemory::begin(unsigned pictures) {
    static_assert(kSlots == 1u << 11);
    stamp_ += pictures;
    loadCount_ = 0;
    Range lost[std::size(gGone)];
    unsigned lostCount;
    bool all;
    LightLock_Lock(&gLock);
    lostCount = gGoneCount, all = gAllGone;
    std::copy(gGone, gGone + gGoneCount, lost);
    gGoneCount = 0, gAllGone = false;
    LightLock_Unlock(&gLock);
    const unsigned used = gRequested.load();
    if (used != gUsed) all = true, gUsed = used, wishCount_ = 0;
    if (all) drop([](const Copy&) { return true; });
    else if (lostCount)
        drop([&](const Copy& c) {
            for (unsigned i = 0; i < lostCount; ++i)
                if (c.from < lost[i].end && c.from + c.bytes > lost[i].at) return true;
            return false;
        });
    if (!used) wishCount_ = 0;

    // Each upload waits for its own transfer interrupt. The byte limit
    // alone cannot bound the cost of many tiny meshes in a single picture.
    // Uncached geometry and images stay available at their original address.
    const unsigned limit = used & kPaced ? 3 * pictures : device::kMostLoads;
    bool evictedMeshes = false, evictedAll = false;
    u32 total = 0;
    for (unsigned i = 0; i < wishCount_ && loadCount_ < limit; ++i) {
        const Wish& w = wishes_[i];
        const u32 room = (w.bytes + kGrain - 1) & ~(kGrain - 1);
        if (total + room > kPictureBytes && total) break;
        if (find(w.from) || !holdsFile(w.from, w.from + w.bytes)) continue;
        if (w.mesh && numbers_.meshBytes + room > kMeshBytes) {
            if (!evictedMeshes) drop([&](const Copy& c) { return c.mesh && stamp_ - c.used > kIdle; });
            evictedMeshes = true;
            if (numbers_.meshBytes + room > kMeshBytes) continue;
        }
        if (copies_.size() >= kSlots / 2) break;
        u32 to = take(room);
        if (!to) {
            if (evictedAll) continue;
            drop([&](const Copy& c) { return stamp_ - c.used > kIdle; });
            evictedAll = evictedMeshes = true;
            if (!(to = take(room))) continue;
        }
        copies_.push_back({w.from, w.bytes, to, room, stamp_, w.mesh});
        remember(unsigned(copies_.size()) - 1);
        ++(w.mesh ? numbers_.meshes : numbers_.images);
        (w.mesh ? numbers_.meshBytes : numbers_.imageBytes) += room;
        loads_[loadCount_++] = {reinterpret_cast<const void*>(w.from), to, (w.bytes + 15) & ~15u};
        total += room;
    }
    wishCount_ = 0;
}

u32 VideoMemory::address(const void* p, u32 bytes, bool mesh) {
    if (!(gUsed & (mesh ? kMeshes : kImages))) return device::physical(p);
    // The transfer engine counts in sixteens.
    const u32 from = u32(p) & ~15u, skipped = u32(p) & 15;
    bytes += skipped;
    if (Copy* c = find(from)) {
        if (bytes > c->bytes) return device::physical(p);
        c->used = stamp_;
        return c->to + skipped;
    }
    if (bytes >= 64 && wishCount_ < kWishes && gUsed && holdsFile(from, from + bytes)) {
        bool known = false;
        for (unsigned i = 0; i < wishCount_ && !known; ++i) known = wishes_[i].from == from;
        if (!known) wishes_[wishCount_++] = {from, bytes, mesh};
    }
    return device::physical(p);
}

u32 VideoMemory::image(const void* p, u32 bytes, bool fourBits) {
    // Keep four-bit textures in shared memory even when bound to the first unit.
    return fourBits ? device::physical(p) : address(p, bytes, false);
}
u32 VideoMemory::mesh(const void* p, u32 bytes) { return address(p, bytes, true); }

} // namespace render
