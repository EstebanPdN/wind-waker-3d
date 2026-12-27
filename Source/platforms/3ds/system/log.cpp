#include "port/log.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

extern "C" void ft_abort(const char* detail) __attribute__((weak, noreturn)); // forge.test builds only

namespace port {
namespace {

constexpr std::size_t kRing = 128 * 1024, kChunk = 16 * 1024;
char gRing[kRing], gChunk[kChunk];
std::size_t gHead, gWritten;         // Bytes since the start
LightLock gRingLock = 1, gFileLock = 1;
LightEvent gKick;
Thread gWriter;
volatile bool gStop;
Handle gFile;
u64 gFilePlace;
void (*gCrashNote)(char*, std::size_t);

// The file is opened and written through the FS service itself: every write is on the card when it returns, and a
// crash handler can still use it.
bool writeFile(const char* text, std::size_t size) {
    u32 done = 0;
    if (!gFile || R_FAILED(FSFILE_Write(gFile, &done, gFilePlace, text, size, FS_WRITE_FLUSH))) return false;
    gFilePlace += done;
    return done == size;
}

void copyOut(std::size_t from, char* out, std::size_t size) {
    const std::size_t at = from % kRing, first = std::min(size, kRing - at);
    std::memcpy(out, gRing + at, first);
    std::memcpy(out + first, gRing, size - first);
}

void drain() {
    LightLock_Lock(&gFileLock);
    for (;;) {
        LightLock_Lock(&gRingLock);
        if (gHead - gWritten > kRing) gWritten = gHead - kRing;
        const std::size_t from = gWritten, size = std::min(kChunk, gHead - from);
        if (size) copyOut(from, gChunk, size);
        LightLock_Unlock(&gRingLock);
        if (!size || !writeFile(gChunk, size)) break;
        LightLock_Lock(&gRingLock);
        gWritten = from + size;
        LightLock_Unlock(&gRingLock);
    }
    LightLock_Unlock(&gFileLock);
}

void writer(void*) {
    while (!gStop) {
        LightEvent_Wait(&gKick);
        svcSleepThread(500'000'000); // Lines that come together are written together
        drain();
    }
}

// The structure libctru passes holds an enum and libctru is built with small enums, this file is not: read by offset.
void crash(ERRF_ExceptionInfo* info, CpuRegisters* r) {
    static bool again;
    if (again) svcExitProcess();
    again = true;
    static char text[3072];
    std::size_t used = 0;
    const auto add = [&](const char* format, auto... values) {
        const int n = std::snprintf(text + used, sizeof text - used, format, values...);
        if (n > 0) used = std::min(sizeof text - 1, used + std::size_t(n));
    };
    const auto* raw = reinterpret_cast<const u32*>(info);
    static constexpr const char* kinds[]{"prefetch abort", "data abort", "undefined instruction", "floating point"};
    add("\nCRASH: %s at %08lx (from %08lx), address %08lx, state %08lx\n", kinds[raw[0] & 3], r->pc, r->lr, raw[2], raw[1]);
    for (int i = 0; i < 13; ++i) add("r%d %08lx%s", i, r->r[i], i % 6 == 5 ? "\n" : "  ");
    add("sp %08lx  cpsr %08lx\n", r->sp, r->cpsr);
    if (gCrashNote) {
        static char note[96];
        gCrashNote(note, sizeof note);
        add("During: %s\n", note);
    }
    add("Stack:");
    MemInfo memory{};
    PageInfo page{};
    u32 codeEnd = 0x00100000;
    if (R_SUCCEEDED(svcQueryMemory(&memory, &page, codeEnd))) codeEnd = memory.base_addr + memory.size;
    const u32 sp = r->sp & ~3u;
    if (R_SUCCEEDED(svcQueryMemory(&memory, &page, sp)) && memory.perm & MEMPERM_READ) {
        const u32 end = memory.base_addr + memory.size;
        unsigned found = 0;
        for (u32 at = sp; at + 4 <= end && at - sp < 0x4000 && found < 60; at += 4) {
            const u32 word = *reinterpret_cast<const u32*>(at);
            if (word >= 0x00100000 && word < codeEnd) add(" %08lx", word), ++found; // arm-none-eabi-addr2line -fCie <elf>
        }
    }
    add("\n");
    svcOutputDebugString(text, used);
    // No lock: the thread that crashed may hold it.
    while (gWritten < gHead) {
        if (gHead - gWritten > kRing) gWritten = gHead - kRing;
        const std::size_t size = std::min(kChunk, gHead - gWritten);
        copyOut(gWritten, gChunk, size);
        if (!writeFile(gChunk, size)) break;
        gWritten += size;
    }
    writeFile(text, used);
    if (ft_abort) {
        text[std::min<std::size_t>(used, 150)] = 0;
        for (char* c = text; *c; ++c)
            if (*c == '\n') *c = ' ';
        ft_abort(text + 1);
    }
    svcExitProcess();
}

} // namespace

bool startLog(const char* path) {
    LightEvent_Init(&gKick, RESET_ONESHOT);
    const std::string last = std::string(path) + ".last";
    std::remove(last.c_str());
    std::rename(path, last.c_str());
    const char* inside = std::strncmp(path, "sdmc:", 5) ? path : path + 5;
    if (R_FAILED(FSUSER_OpenFileDirectly(&gFile, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, inside), FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) gFile = 0;
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    gWriter = threadCreate(writer, nullptr, 8 * 1024, std::min<s32>(priority + 8, 0x3F), -2, false);
    return gFile && gWriter;
}

void stopLog() {
    if (gWriter) {
        gStop = true;
        LightEvent_Signal(&gKick);
        threadJoin(gWriter, U64_MAX);
        threadFree(gWriter);
        gWriter = nullptr;
    }
    drain();
    if (gFile) FSFILE_Close(gFile);
    gFile = 0;
}

void flushLog() { drain(); }

bool dumpRecentLog(const char* path) {
    char* copy = static_cast<char*>(std::malloc(kRing));
    if (!copy) return false;
    LightLock_Lock(&gRingLock);
    const auto count = std::min(gHead, kRing);
    copyOut(gHead - count, copy, count);
    LightLock_Unlock(&gRingLock);
    auto* f = std::fopen(path, "wb");
    bool ok = f && std::fwrite(copy, 1, count, f) == count;
    if (f) ok &= std::fclose(f) == 0;
    std::free(copy);
    return ok;
}

void logBytes(const char* text, std::size_t size) {
    svcOutputDebugString(text, size);
    LightLock_Lock(&gRingLock);
    for (std::size_t i = 0; i < size; ++i) gRing[(gHead + i) % kRing] = text[i];
    gHead += size;
    LightLock_Unlock(&gRingLock);
    if (gWriter) LightEvent_Signal(&gKick);
}

void log(const char* format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n > 0) logBytes(line, std::min<std::size_t>(std::size_t(n), sizeof line - 1));
}

void catchCrashes(void (*note)(char*, std::size_t)) {
    gCrashNote = note;
    static char stack[0x2000] __attribute__((aligned(8)));
    threadOnException(crash, stack + sizeof stack, WRITE_DATA_TO_HANDLER_STACK);
}

} // namespace port
