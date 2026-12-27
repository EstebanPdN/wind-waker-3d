#include "archive.hpp"

namespace ww::convert {

bool isYaz0(View v) { return v.size >= 16 && v.starts("Yaz0"); }

Bytes yaz0Decode(View v) {
    if (!isYaz0(v)) throw FormatError("no Yaz0 stream");
    const std::size_t size = v.u32(4);
    Bytes out;
    out.reserve(size);
    std::size_t at = 16;
    while (out.size() < size) {
        const std::uint8_t code = v.u8(at++);
        for (int bit = 7; bit >= 0 && out.size() < size; --bit) {
            if (code >> bit & 1) {
                out.push_back(v.u8(at++));
                continue;
            }
            const std::uint8_t a = v.u8(at), b = v.u8(at + 1);
            at += 2;
            const std::size_t distance = (std::size_t(a & 15) << 8 | b) + 1;
            std::size_t count = a >> 4;
            count = count ? count + 2 : std::size_t(v.u8(at++)) + 0x12;
            if (distance > out.size()) throw FormatError("a Yaz0 stream refers to bytes before its start");
            for (std::size_t i = 0; i < count && out.size() < size; ++i) out.push_back(out[out.size() - distance]);
        }
    }
    return out;
}

Bytes decoded(Bytes b) { return isYaz0(b) ? yaz0Decode(b) : std::move(b); }

bool isArchive(View v) { return v.size >= 0x40 && v.starts("RARC"); }

Archive openArchive(Bytes b) {
    Archive a;
    a.bytes = std::move(b);
    const View v(a.bytes);
    if (!isArchive(v)) throw FormatError("no RARC archive");
    const std::size_t info = v.u32(0x08), files = info + v.u32(0x0C);
    const std::uint32_t folders = v.u32(info + 0x00), entries = v.u32(info + 0x08);
    const std::size_t folderTable = info + v.u32(info + 0x04), entryTable = info + v.u32(info + 0x0C),
                      names = info + v.u32(info + 0x14);
    for (std::uint32_t d = 0; d < folders; ++d) {
        const std::size_t f = folderTable + d * 16;
        const std::string folder = v.text(names + v.u32(f + 4));
        const std::string type(reinterpret_cast<const char*>(v.sub(f, 4).data), 4);
        const std::uint32_t count = v.u16(f + 10), first = v.u32(f + 12);
        for (std::uint32_t i = first; i < first + count; ++i) {
            if (i >= entries) throw FormatError("a folder of an archive ends outside of its table");
            const std::size_t e = entryTable + i * 20;
            const std::uint32_t word = v.u32(e + 4);
            const std::uint8_t attributes = std::uint8_t(word >> 24);
            if (!(attributes & 1)) continue; // A folder.
            ArchiveFile file{folder, type, v.text(names + (word & 0xFFFFFF)), v.u16(e), attributes,
                             std::uint32_t(files + v.u32(e + 8)), v.u32(e + 12)};
            v.need(file.offset, file.length);
            a.files.push_back(std::move(file));
        }
    }
    return a;
}

} // namespace ww::convert
