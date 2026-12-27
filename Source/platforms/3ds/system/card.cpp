// The memory card: one file on the SD card.
//
// It is the GameCube's own form of an exported save (.gci: the card's entry for the file, 64 bytes, then the file as
// it lies on the card), so a save can come from a GameCube or an emulator and go back there. The game writes in many
// small steps; the file is written once, when the game closes it, first beside the old one and then in its place.
#include "port/log.hpp"
#include "port/host.hpp"

#include <dolphin/card.h>
#include <dolphin/os.h>

#include <algorithm>
#include <cerrno>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

constexpr u32 kBlock = 0x2000;
constexpr s32 kFree = 251 * s32(kBlock); // Of an empty card of 251 blocks
constexpr const char* kName = "gczelda";

struct Head {                            // Big-endian, as on the card
    char game[4], company[2];
    u8 unused, bannerFormat;
    char name[32];
    u8 time[4], iconAddress[4], iconFormat[2], iconSpeed[2];
    u8 permission, copies, first[2], blocks[2], unused2[2], comment[4];
};
static_assert(sizeof(Head) == 64);

void put(u8* to, u32 v, int bytes) { for (int i = bytes; i--; v >>= 8) to[i] = u8(v); }
u32 get(const u8* from, int bytes) { u32 v = 0; for (int i = 0; i < bytes; ++i) v = v << 8 | from[i]; return v; }

std::string gPath;
u8* gImage;                              // The head and the file, once there is one
u32 gSize;
bool gChanged, gInvalid;

bool load() {
    if (gImage) return true;
    if (gPath.empty()) return false;
    for (const std::string& path : {gPath, gPath + ".new"}) { // The second: written, but the console went off before the exchange
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) {
            if (errno == ENOENT) continue;
            gInvalid = true;
            return false;
        }
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::rewind(f);
        u8* image = size == long(sizeof(Head) + 12 * kBlock) ? static_cast<u8*>(std::malloc(std::size_t(size))) : nullptr;
        const bool fine = image && std::fread(image, 1, std::size_t(size), f) == std::size_t(size);
        std::fclose(f);
        const auto* head = reinterpret_cast<const Head*>(image);
        if (fine && !std::memcmp(head->game, WW_DISC_ID, 4) &&
            !std::memcmp(head->company, "01", 2) && !std::strncmp(head->name, kName, 32) &&
            get(head->blocks, 2) == 12) {
            gImage = image, gSize = u32(size);
            port::log("Save: %s, %ld bytes\n", path.c_str(), size);
            return true;
        }
        std::free(image);
        port::log("Save: refusing to replace %s (expected a 12-block %s GCI)\n", path.c_str(), WW_DISC_ID);
        gInvalid = true;
        return false;
    }
    return false;
}

s32 store() {
    if (!gChanged || !gImage) return CARD_RESULT_READY;
    auto* head = reinterpret_cast<Head*>(gImage);
    put(head->time, u32(OSGetTime() / OS_TIMER_CLOCK), 4);
    if (gPath.empty()) {
        gChanged = false;
        return CARD_RESULT_READY;
    }
    const std::string fresh = gPath + ".new", old = gPath + ".old";
    std::FILE* f = std::fopen(fresh.c_str(), "wb");
    bool fine = f && std::fwrite(gImage, 1, gSize, f) == gSize;
    if (f) fine &= std::fclose(f) == 0;
    if (!fine) {
        port::log("Save: %s cannot be written\n", fresh.c_str());
        return CARD_RESULT_IOERROR;
    }
    struct stat previous{};
    if (!stat(gPath.c_str(), &previous)) {
        if (std::remove(old.c_str()) && errno != ENOENT) return CARD_RESULT_IOERROR;
        if (std::rename(gPath.c_str(), old.c_str())) return CARD_RESULT_IOERROR;
    } else if (errno != ENOENT) return CARD_RESULT_IOERROR;
    if (std::rename(fresh.c_str(), gPath.c_str())) return CARD_RESULT_IOERROR;
    gChanged = false;
    port::log("Save: written, %lu bytes\n", gSize);
    return CARD_RESULT_READY;
}

u8* bytes(const CARDFileInfo* f, s32 length, s32 offset) {
    if (!gImage || offset < 0 || length < 0 || u32(offset) + u32(length) > gSize - sizeof(Head) || f->fileNo) return nullptr;
    return gImage + sizeof(Head) + offset;
}

} // namespace

namespace os {
void saveTo(const char* path) {
    gPath = path;
    if (gPath.empty()) return;
    const auto slash = gPath.find_last_of('/');
    const auto name = gPath.substr(slash + 1);
    if (name != "memorycard.gci" && name != "memorycard-pal.gci") return;
    const std::string root = gPath.substr(0, slash + 1);
    const std::string region = root + (WW_VERSION == 3 ? "EUR" : "USA");
    const std::string card = region + "/Card A";
    const std::string dolphin = card + (WW_VERSION == 3 ? "/01-GZLP-gczelda.gci" : "/01-GZLE-gczelda.gci");
    const auto exists = [](const std::string& file) {
        struct stat status{};
        return !stat(file.c_str(), &status) || errno != ENOENT;
    };
    // Prefer an explicitly imported GCI. Keep writing legacy cards in place
    // so an upgrade cannot leave two divergent copies of the same save.
    if (!exists(dolphin) && !exists(dolphin + ".new") && (exists(gPath) || exists(gPath + ".new"))) return;
    if ((mkdir(region.c_str(), 0777) && errno != EEXIST) ||
        (mkdir(card.c_str(), 0777) && errno != EEXIST)) {
        port::log("Save: cannot prepare Dolphin folder\n");
        gInvalid = true;
    }
    gPath = dolphin;
}
} // namespace os

extern "C" {

void CARDInit(const char*, const char*) {}
int CARDProbe(s32 channel) { return channel == 0; }
s32 CARDProbeEx(s32 channel, s32* size, s32* sector) {
    if (channel) return CARD_RESULT_NOCARD;
    if (size) *size = 16;                // Megabits: 251 blocks
    if (sector) *sector = s32(kBlock);
    return CARD_RESULT_READY;
}
s32 CARDMount(s32 channel, void*, CARDCallback) {
    if (channel) return CARD_RESULT_NOCARD;
    load();
    return gInvalid ? CARD_RESULT_IOERROR : CARD_RESULT_READY;
}
s32 CARDUnmount(s32) { return store(); }
s32 CARDCheck(s32) { return CARD_RESULT_READY; }
s32 CARDFormat(s32) {                    // Also asked of a card that is new
    if (gInvalid) return CARD_RESULT_IOERROR;
    std::free(gImage);
    gImage = nullptr, gSize = 0, gChanged = false;
    if (!gPath.empty()) std::rename(gPath.c_str(), (gPath + ".old").c_str());
    return CARD_RESULT_READY;
}
s32 CARDFreeBlocks(s32, s32* free, s32* files) {
    if (free) *free = kFree - (gImage ? s32(gSize - sizeof(Head)) : 0);
    if (files) *files = CARD_MAX_FILE - (gImage ? 1 : 0);
    return CARD_RESULT_READY;
}
s32 CARDGetSerialNo(s32, u64* number) {
    *number = 0x5757334453ull;           // The game only asks whether it is still the same card
    return CARD_RESULT_READY;
}

s32 CARDCreate(s32 channel, const char* name, u32 size, CARDFileInfo* f) {
    if (gInvalid) return CARD_RESULT_IOERROR;
    if (gImage) return CARD_RESULT_EXIST;
    size = (size + kBlock - 1) & ~(kBlock - 1);
    gImage = static_cast<u8*>(std::calloc(1, sizeof(Head) + size));
    if (!gImage) return CARD_RESULT_INSSPACE;
    gSize = sizeof(Head) + size;
    auto* head = reinterpret_cast<Head*>(gImage);
    std::memcpy(head->game, WW_DISC_ID, 4);
    std::memcpy(head->company, "01", 2);
    head->unused = 0xFF;
    std::strncpy(head->name, name, sizeof head->name);
    put(head->iconAddress, 0xFFFFFFFF, 4);
    put(head->comment, 0xFFFFFFFF, 4);
    head->permission = CARD_ATTR_PUBLIC;
    put(head->first, CARD_NUM_SYSTEM_BLOCK, 2);
    put(head->blocks, size / kBlock, 2);
    head->unused2[0] = head->unused2[1] = 0xFF;
    gChanged = true;
    *f = {channel, 0, 0, s32(size), CARD_NUM_SYSTEM_BLOCK};
    return CARD_RESULT_READY;
}
s32 CARDOpen(s32 channel, const char* name, CARDFileInfo* f) {
    if (!load() || std::strncmp(name, kName, 32)) return gInvalid ? CARD_RESULT_IOERROR : CARD_RESULT_NOFILE;
    *f = {channel, 0, 0, s32(gSize - sizeof(Head)), CARD_NUM_SYSTEM_BLOCK};
    return CARD_RESULT_READY;
}
s32 CARDClose(CARDFileInfo*) { return store(); }

s32 CARDRead(const CARDFileInfo* f, void* to, s32 length, s32 offset) {
    const u8* from = bytes(f, length, offset);
    if (!from) return CARD_RESULT_LIMIT;
    std::memcpy(to, from, u32(length));
    return CARD_RESULT_READY;
}
s32 CARDWrite(const CARDFileInfo* f, const void* from, s32 length, s32 offset) {
    u8* to = bytes(f, length, offset);
    if (!to) return CARD_RESULT_LIMIT;
    std::memcpy(to, from, u32(length));
    gChanged = true;
    return CARD_RESULT_READY;
}

s32 CARDGetStatus(s32, s32 file, CARDStat* s) {
    if (!gImage || file) return CARD_RESULT_NOFILE;
    const auto* head = reinterpret_cast<const Head*>(gImage);
    std::memset(s, 0, sizeof *s);
    std::memcpy(s->fileName, head->name, 32);
    s->length = gSize - sizeof(Head);
    s->time = get(head->time, 4);
    std::memcpy(s->gameName, head->game, 4);
    std::memcpy(s->company, head->company, 2);
    s->bannerFormat = head->bannerFormat;
    s->iconAddr = get(head->iconAddress, 4);
    s->iconFormat = u16(get(head->iconFormat, 2));
    s->iconSpeed = u16(get(head->iconSpeed, 2));
    s->commentAddr = get(head->comment, 4);
    return CARD_RESULT_READY;
}
s32 CARDSetStatus(s32, s32 file, const CARDStat* s) {
    if (!gImage || file) return CARD_RESULT_NOFILE;
    auto* head = reinterpret_cast<Head*>(gImage);
    head->bannerFormat = s->bannerFormat;
    put(head->iconAddress, s->iconAddr, 4);
    put(head->iconFormat, s->iconFormat, 2);
    put(head->iconSpeed, s->iconSpeed, 2);
    put(head->comment, s->commentAddr, 4);
    gChanged = true;
    return CARD_RESULT_READY;
}

} // extern "C"
