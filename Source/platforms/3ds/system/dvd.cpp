// The game's disc: the data file on the SD card (port/data_file.hpp), behind the SDK's functions.
//
// Reading is the SD card's work and not the processor's: a thread that reads sleeps, others go on. A read costs about
// the same for one byte as for 64 KB, so small ones bring their neighbourhood along; the loaders look at the head of a
// file before they fetch it.
#include "port/log.hpp"
#include <cstdlib>
#include "port/host.hpp"
#include "port/data_file.hpp"
#include "port/parts.hpp"
#include "render/native_format.h"
#include "render/render.hpp"

#include <dolphin/dvd.h>
#include <dolphin/os.h>

extern "C" {
#include <3ds/allocator/linear.h>
#include <3ds/result.h>
#include <3ds/services/fs.h>
#include <3ds/svc.h>
#include <3ds/synchronization.h>
#include <3ds/thread.h>
}

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using data_file::Entry;
using data_file::kFolder;

constexpr u32 kPiece = 256 * 1024;       // Of a big read: others get their turn between two
constexpr u32 kNear = 32 * 1024;         // What a small read brings along
constexpr u32 kStream = 192 * 1024;      // Old 3DS: several frames of sequential THP data

Handle gFile;
data_file::Header gHeader;
Entry* gEntry;
const char* gNames;
s32 gFolder;                             // The current one
DVDDiskID gDisc;
volatile bool gBroken;

LightLock gNearLock = 1;
u8* gNear;
u32 gNearAt = 0xFFFFFFFF, gNearBytes;
u32 gNearCapacity = kNear;
u32 gFilmAt[2]{};
u64 gBytes, gReads, gTicks;
bool gLogReads;

bool readCard(u32 at, void* to, u32 size) {
    u32 done = 0;
    const u64 start = svcGetSystemTick();
    const Result r = FSFILE_Read(gFile, &done, at, to, size);
    gTicks += svcGetSystemTick() - start;
    gBytes += size, ++gReads;
    if (R_SUCCEEDED(r) && done == size) return true;
    port::log("The SD card did not give %lu bytes at %lu: %08lx, %lu read\n", size, at, r, done);
    return false;
}

// The graphics chip reads much of it.
void loaded(void* target, u32 size) {
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(target), size);
    render::fileLoaded(target, size);
}

bool read(u32 at, void* target, u32 size, bool film = false) {
    auto* to = static_cast<u8*>(target);
    // A frame is usually a few tens of KiB. Avoid one SD request per
    // picture on Old hardware while retaining the short window for assets.
    const u32 window = film ? gNearCapacity : kNear;
    if (size <= window / 2) {
        LightLock_Lock(&gNearLock);
        bool fine = true;
        if (at < gNearAt || at + size > gNearAt + gNearBytes || gNearAt == 0xFFFFFFFF) {
            const u32 from = at & ~(data_file::kAlign - 1);
            gNearAt = 0xFFFFFFFF;
            gNearBytes = std::min(window, gHeader.size - from);
            fine = size + (at - from) <= gNearBytes && readCard(from, gNear, gNearBytes);
            if (fine) gNearAt = from;
        }
        if (fine) std::memcpy(to, gNear + (at - gNearAt), size);
        LightLock_Unlock(&gNearLock);
        if (fine) loaded(target, size);
        return fine;
    }
    // Its beginning is often there already.
    u32 left = size;
    LightLock_Lock(&gNearLock);
    if (gNearAt != 0xFFFFFFFF && at >= gNearAt && at < gNearAt + gNearBytes) {
        const u32 there = std::min(left, gNearAt + gNearBytes - at) & ~(data_file::kAlign - 1);
        std::memcpy(to, gNear + (at - gNearAt), there);
        to += there, at += there, left -= there;
    }
    LightLock_Unlock(&gNearLock);
    while (left) {
        const u32 piece = std::min(left, kPiece);
        if (!readCard(at, to, piece)) return false;
        to += piece, at += piece, left -= piece;
    }
    loaded(target, size);
    return true;
}

const char* nameOf(s32 e) { return gNames + (gEntry[e].name & ~kFolder); }
bool isFolder(s32 e) { return gEntry[e].name & kFolder; }

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

s32 find(const char* path) {
    s32 at = gFolder;
    if (*path == '/') at = 0, ++path;
    while (*path) {
        const char* end = path;
        while (*end && *end != '/') ++end;
        const u32 length = u32(end - path);
        const bool more = *end == '/';
        if (length == 1 && path[0] == '.') {
        } else if (length == 2 && path[0] == '.' && path[1] == '.') {
            at = s32(gEntry[at].offset);
        } else if (length) {
            s32 found = -1;
            for (s32 i = at + 1; i < s32(gEntry[at].size); i = isFolder(i) ? s32(gEntry[i].size) : i + 1) {
                if (more && !isFolder(i)) continue;
                const char* name = nameOf(i);
                u32 n = 0;
                while (n < length && lower(name[n]) == lower(path[n]) && name[n]) ++n;
                if (n == length && !name[n]) { found = i; break; }
            }
            if (found < 0) return -1;
            at = found;
        }
        path = more ? end + 1 : end;
    }
    return at;
}

// ---- Reads that somebody does not wait for -------------------------------------------------------------------------

struct Request {
    DVDFileInfo* file;
    void* to;
    s32 size, offset;
    DVDCallback callback;
};
constexpr s32 kRequests = 32;
OSMessageQueue gQueue;
OSMessage gMessages[kRequests];
Request gRequest[kRequests];
unsigned gNextRequest;
OSThread gThread;

s32 readFile(DVDFileInfo* f, void* to, s32 size, s32 offset) {
    f->cb.state = DVD_STATE_BUSY;
    f->cb.transferredSize = 0;
    const double start = os::milliseconds();
    // Files are asked for in blocks of 32 bytes and end where they end; behind the end lies the padding to the next.
    const u32 end = (f->length + 31) & ~31u;
    if (u32(offset) >= end) size = 0;
    else size = s32(std::min(u32(size), end - u32(offset)));
    const bool film = f->startAddr == gFilmAt[0] || f->startAddr == gFilmAt[1];
    if (size > 0 && !read(f->startAddr + u32(offset), to, u32(size), film)) {
        gBroken = true;
        f->cb.state = DVD_STATE_FATAL_ERROR;
        return DVD_RESULT_FATAL_ERROR;
    }
    if (gLogReads && size > 0) {
        s32 entry = 0;
        while (entry < s32(gHeader.entries) - 1 && (isFolder(entry) || gEntry[entry].offset != f->startAddr)) ++entry;
        port::log("%.0f ms: read %s from %ld, %ld bytes, in %.1f ms%s\n", start, nameOf(entry), offset, size, os::milliseconds() - start,
                  OSGetCurrentThread() == &gThread ? "" : "; its thread waited");
    }
    f->cb.transferredSize = u32(size);
    f->cb.state = DVD_STATE_END;
    return size;
}

void* serve(void*) {
    for (;;) {
        OSMessage message;
        OSReceiveMessage(&gQueue, &message, OS_MESSAGE_BLOCK);
        BOOL level = OSDisableInterrupts();
        const Request r = *static_cast<Request*>(message);
        if (r.file) r.file->cb.state = DVD_STATE_BUSY;
        OSRestoreInterrupts(level);
        if (!r.file) continue;           // Cancelled
        const s32 result = readFile(r.file, r.to, r.size, r.offset);
        if (!r.callback) continue;
        level = OSDisableInterrupts();
        r.callback(result, r.file);
        OSRestoreInterrupts(level);
    }
}

} // namespace

namespace os {

// Both rev. 0 discs have the same Opening archive. Read the first reduced
// level of demo_1.bti from the player's data before the DVD worker starts.
// No title graphic, extra SD file or private graphics pack is required.
bool prologue(u16* dst) {
    const s32 id = find("/res/Object/Opening.arc");
    constexpr unsigned bytes = 256 * 256 * 4;
    constexpr unsigned at = 2048 + 512 * 512 * 4;
    if (id < 0 || isFolder(id) || gEntry[id].size < at + bytes) return false;
    const auto start = gEntry[id].offset;
    alignas(4) u8 head[2048];
    if (!readCard(start, head, sizeof head) || std::memcmp(head, "RARC", 4) ||
        std::memcmp(head + 525, "demo_1.bti", 11)) return false;
    native::Image img;
    std::memcpy(&img, head + 1920, sizeof img);
    if (img.format != native::PixelFormat::RGBA8 || img.width != 660 || img.height != 612 ||
        img.widthLog2 != 9 || img.heightLog2 != 9 || img.halved != 1 || img.levels < 2 ||
        img.data != 128 || img.dataSize < 5 * bytes) return false;
    auto* pixels = static_cast<u8*>(std::malloc(bytes));
    if (!pixels) return false;
    const bool ok = readCard(start + at, pixels, bytes);
    if (ok) {
        for (unsigned x = 0; x < 320; ++x) {
            for (unsigned y = 0; y < 240; ++y) {
                const unsigned sx = x * 165 / 320, sy = 3 + y * 165 / 320;
                const u8* p = pixels + 4 * native::texelIndex(sx, 255 - sy, 256);
                const unsigned v = (77 * p[3] + 150 * p[2] + 29 * p[1]) >> 8;
                dst[x * 240 + 239 - y] = u16(((4 + 12*v/255) >> 3) << 11 |
                    ((12 + 26*v/255) >> 2) << 5 | ((20 + 36*v/255) >> 3));
            }
        }
    }
    std::free(pixels);
    return ok;
}

const char* openData(const char* path) {
    if (std::strncmp(path, "sdmc:", 5) == 0) path += 5;
    if (R_FAILED(FSUSER_OpenFileDirectly(&gFile, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0)))
        return "The game data is missing. Copy data.waker to the folder 3ds/WindWaker of the SD card.";
    u64 size = 0;
    FSFILE_GetSize(gFile, &size);
    if (!readCard(0, &gHeader, sizeof gHeader) || std::memcmp(gHeader.magic, data_file::kMagic, 8)) return "data.waker is not the game data of this port.";
    if (gHeader.version != data_file::kVersion || gHeader.formatVersion != native::kVersion) return "data.waker was made for another version of the port. Make it again with the converter.";
    if (std::memcmp(gHeader.disc, WW_DISC_ID "\0", 8)) return "This build needs data.waker from " WW_DISC_ID ". Check the disc region.";
    if (!data_file::validHeader(gHeader, size)) return "Incomplete or invalid data.waker. Convert the full disc and copy it again.";
    auto* table = static_cast<char*>(std::malloc(gHeader.entries * sizeof(Entry) + gHeader.nameBytes));
    if (os::old3ds()) gNearCapacity = kStream;
    gNear = static_cast<u8*>(std::malloc(gNearCapacity));
    if (!gNear && gNearCapacity > kNear) {
        gNearCapacity = kNear;
        gNear = static_cast<u8*>(std::malloc(kNear));
    }
    if (!table || !gNear) return "Not enough memory for the table of files.";
    gEntry = reinterpret_cast<Entry*>(table);
    gNames = table + gHeader.entries * sizeof(Entry);
    if (!readCard(gHeader.entryOffset, gEntry, gHeader.entries * sizeof(Entry)) || !readCard(gHeader.nameOffset, table + gHeader.entries * sizeof(Entry), gHeader.nameBytes))
        return "data.waker cannot be read.";
    if (!data_file::validTable(gHeader, gEntry, gNames)) return "The data.waker file index is damaged.";
    unsigned movieIndex = 0;
    for (const char* movie : {"/thpdemo/title_loop.thp", "/thpdemo/end_st_epilogue.thp"}) {
        const s32 e = find(movie);
        if (e < 0 || isFolder(e) || !gEntry[e].size) return "Missing movie in data.waker. Convert the full disc.";
        gFilmAt[movieIndex++] = gEntry[e].offset;
    }
    std::memcpy(gDisc.gameName, gHeader.disc, 4);
    std::memcpy(gDisc.company, gHeader.disc + 4, 2);
    gDisc.gameVersion = u8(gHeader.disc[7]);

    const s32 parts = find("/native/parts.bin");
    if (parts < 0 || isFolder(parts) || gEntry[parts].size > 8 * 1024 * 1024) return "data.waker has no small drawings (native/parts.bin).";
    void* memory = linearMemAlign(gEntry[parts].size, native::kGpuAlign);
    if (!memory || !read(gEntry[parts].offset, memory, gEntry[parts].size) || !parts::use(memory, gEntry[parts].size)) return "The small drawings (native/parts.bin) cannot be used.";
    port::log("Data: %.6s, %lu entries, %lu MB\n", gHeader.disc, gHeader.entries, gHeader.size >> 20);
    return nullptr;
}

void logReads(bool on) { gLogReads = on; }
DiscNumbers discNumbers() { return {gBytes, unsigned(gReads), double(gTicks) / 268111.856}; }

} // namespace os

extern "C" {

void DVDInit(void) {
    if (gThread.state) return;
    OSInitMessageQueue(&gQueue, gMessages, kRequests);
    OSCreateThread(&gThread, serve, nullptr, nullptr, 0, 4, OS_THREAD_ATTR_DETACH);
    OSResumeThread(&gThread);
}

s32 DVDConvertPathToEntrynum(const char* path) { return find(path); }

BOOL DVDFastOpen(s32 entry, DVDFileInfo* f) {
    if (entry < 0 || entry >= s32(gHeader.entries) || isFolder(entry)) return FALSE;
    f->startAddr = gEntry[entry].offset;
    f->length = gEntry[entry].size;
    f->callback = nullptr;
    f->cb.state = DVD_STATE_END;
    return TRUE;
}
BOOL DVDOpen(const char* path, DVDFileInfo* f) {
    const s32 entry = find(path);
    if (entry < 0) port::log("DVDOpen: there is no %s\n", path);
    return entry >= 0 && DVDFastOpen(entry, f);
}
BOOL DVDClose(DVDFileInfo* f) {
    DVDCancel(&f->cb);
    return TRUE;
}

s32 DVDReadPrio(DVDFileInfo* f, void* to, s32 size, s32 offset, s32) { return readFile(f, to, size, offset); }

BOOL DVDReadAsyncPrio(DVDFileInfo* f, void* to, s32 size, s32 offset, DVDCallback callback, s32) {
    f->cb.state = DVD_STATE_WAITING;
    const BOOL level = OSDisableInterrupts();
    Request& r = gRequest[gNextRequest++ % kRequests];
    r = {f, to, size, offset, callback};
    OSSendMessage(&gQueue, &r, OS_MESSAGE_BLOCK);
    OSRestoreInterrupts(level);
    return TRUE;
}

s32 DVDGetFileInfoStatus(const DVDFileInfo* f) { return f->cb.state; }
s32 DVDGetCommandBlockStatus(const DVDCommandBlock* b) { return b->state; }
s32 DVDCancel(volatile DVDCommandBlock* b) {
    const BOOL level = OSDisableInterrupts();
    if (b->state == DVD_STATE_WAITING) {
        for (Request& r : gRequest)
            if (r.file && &r.file->cb == b) r.file = nullptr;
        b->state = DVD_STATE_CANCELED;
    }
    OSRestoreInterrupts(level);
    while (b->state == DVD_STATE_BUSY) svcSleepThread(1'000'000); // The card finishes what it began
    return DVD_RESULT_GOOD;
}

// Music that the disc drive plays by itself: the game has none.
int DVDCancelStreamAsync(DVDCommandBlock*, DVDCBCallback) { return FALSE; }
int DVDStopStreamAtEndAsync(DVDCommandBlock*, DVDCBCallback) { return FALSE; }
int DVDGetStreamPlayAddrAsync(DVDCommandBlock*, DVDCBCallback) { return FALSE; }
BOOL DVDPrepareStreamAsync(DVDFileInfo*, u32, u32, DVDCallback) { return FALSE; }

BOOL DVDChangeDir(const char* path) {
    const s32 e = find(path);
    if (e < 0 || !isFolder(e)) return FALSE;
    gFolder = e;
    return TRUE;
}
int DVDOpenDir(const char* path, DVDDir* d) {
    const s32 e = find(path);
    if (e < 0 || !isFolder(e)) return FALSE;
    d->entryNum = u32(e), d->location = u32(e) + 1, d->next = gEntry[e].size;
    return TRUE;
}
int DVDReadDir(DVDDir* d, DVDDirEntry* out) {
    const u32 at = d->location;
    if (at <= d->entryNum || at >= d->next) return FALSE;
    out->entryNum = at;
    out->isDir = isFolder(s32(at));
    out->name = const_cast<char*>(nameOf(s32(at)));
    d->location = isFolder(s32(at)) ? gEntry[at].size : at + 1;
    return TRUE;
}
int DVDCloseDir(DVDDir*) { return TRUE; }

DVDDiskID* DVDGetCurrentDiskID(void) { return &gDisc; }
s32 DVDGetDriveStatus(void) { return gBroken ? DVD_STATE_FATAL_ERROR : DVD_STATE_END; }
BOOL DVDCheckDisk(void) { return !gBroken; }

} // extern "C"
