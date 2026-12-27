// The game's data on the SD card: one file, made by the Mac's converter from the owner's disc (Tools/convert, "pack").
//
// It keeps the disc's own table: folders and files have the numbers they have on the disc, because the game remembers
// files by them. Behind it lie the files, converted and not compressed.
#ifndef WW_PORT_DATA_FILE_HPP
#define WW_PORT_DATA_FILE_HPP

#include <cstdint>
#include <initializer_list>

namespace data_file {

constexpr char kMagic[8]{'W', 'W', '3', 'D', 'S', 'D', 'A', 'T'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kComplete = 0x31524B57; // WKR1, full data.waker including movies
constexpr std::uint32_t kAlign = 0x200; // Of every file: whole sectors are read straight to their place

struct Header {
    char magic[8];
    std::uint32_t version;
    char disc[8];                    // Game ID, disc number and revision
    std::uint32_t entries, entryOffset;
    std::uint32_t nameBytes, nameOffset;
    std::uint32_t formatVersion;     // native::kVersion of the models
    std::uint32_t files;             // Of the disc
    std::uint32_t size;              // Of the whole file, to notice an incomplete copy
    std::uint32_t base[2];           // Of a file with changes only: size and sum() of the one it belongs to
    std::uint32_t reserved[2];       // Full images: kComplete and sum() of the final table
};
static_assert(sizeof(Header) == 64);

// Entry 0 is the root. A folder's entries follow it, up to `end`.
struct Entry {
    std::uint32_t name;              // Offset in the names; the highest bit: a folder
    std::uint32_t offset;            // Of a file: from the start of the whole; of a folder: the folder it lies in
    std::uint32_t size;              // Of a file: bytes; of a folder: the entry behind its last one
};
constexpr std::uint32_t kFolder = 0x80000000u;

// Tells two data files apart by their tables.
inline std::uint32_t sum(const Entry* entry, std::uint32_t entries) {
    std::uint32_t s = 2166136261u;
    for (std::uint32_t i = 0; i < entries; ++i)
        for (const std::uint32_t v : {entry[i].offset, entry[i].size}) s = (s ^ v) * 16777619u;
    return s;
}

// Validate before allocating or following any offsets from the SD card.
inline bool validHeader(const Header& h, std::uint64_t bytes) {
    return h.reserved[0] == kComplete && !h.base[0] && !h.base[1] &&
           bytes == h.size && h.entries >= 3 && h.entries <= 65535 &&
           h.entryOffset == sizeof(Header) && h.nameOffset == sizeof(Header) + h.entries * sizeof(Entry) &&
           h.nameBytes && h.nameBytes <= 1024 * 1024 && h.nameOffset + h.nameBytes <= h.size &&
           h.files && h.files < h.entries;
}

inline bool validTable(const Header& h, const Entry* e, const char* names) {
    if (sum(e, h.entries) != h.reserved[1] || names[h.nameBytes - 1] || names[0] ||
        e[0].name != kFolder || e[0].offset || e[0].size != h.entries) return false;
    std::uint32_t parent = 0, files = 0;
    for (std::uint32_t i = 1; i < h.entries; ++i) {
        while (i == e[parent].size) parent = e[parent].offset;
        const auto& row = e[i];
        const auto name = row.name & ~kFolder;
        if (name >= h.nameBytes || !names[name] || names[name - 1]) return false;
        if (row.name & kFolder) {
            if (row.offset != parent || row.size <= i || row.size > e[parent].size) return false;
            parent = i;
        } else {
            if (row.offset % kAlign || row.offset < h.nameOffset + h.nameBytes ||
                row.offset > h.size || row.size > h.size - row.offset || !row.size) return false;
            ++files;
        }
    }
    return files == h.files + 1; // The extra file is native/parts.bin.
}

} // namespace data_file

#endif // WW_PORT_DATA_FILE_HPP
