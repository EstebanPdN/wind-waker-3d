#include "disc.hpp"
#include <cctype>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ww::convert {

Disc::Disc(const std::string& path) {
    handle = ::open(path.c_str(), O_RDONLY);
    struct stat info {};
    if (handle < 0 || ::fstat(handle, &info) != 0) throw FormatError("cannot open " + path);
    bytes = std::uint64_t(info.st_size);
    const Bytes head = read(0, 0x440);
    const View h(head);
    gameId.assign(reinterpret_cast<const char*>(head.data()), 6);
    if (h.u32(0x1C) != 0xC2339F3D) throw FormatError(path + " is no GameCube disc image");
    if ((gameId != "GZLE01" && gameId != "GZLP01") || head[6] || head[7])
        throw FormatError("Use The Wind Waker for GameCube, USA GZLE01 or Europe GZLP01, revision 0.");
    const std::uint32_t fstOffset = h.u32(0x424), fstSize = h.u32(0x428);
    if (fstSize < 13 || fstSize > 16 * 1024 * 1024) throw FormatError("invalid disc file table size");
    fst = read(fstOffset, fstSize);
    const View f(fst);
    const std::uint32_t entries = f.u32(8);
    if (f.u32(0) != 0x01000000 || f.u32(4) || entries < 2 || entries > 65532)
        throw FormatError("invalid disc root");
    const View names = f.from(std::size_t(entries) * 12);
    struct Folder { std::string path; std::uint32_t end; };
    std::vector<Folder> folders{{"", entries}};
    for (std::uint32_t i = 1; i < entries; ++i) {
        while (i >= folders.back().end) folders.pop_back();
        const std::uint32_t word = f.u32(i * 12), a = f.u32(i * 12 + 4), b = f.u32(i * 12 + 8);
        const std::string full = folders.back().path + "/" + names.text(word & 0xFFFFFF);
        if (word >> 24) {
            if (word >> 24 != 1 || b <= i || b > folders.back().end || a >= i)
                throw FormatError("invalid folder in disc table");
            folders.push_back({full, b});
        } else {
            if (a > bytes || b > bytes - a) throw FormatError("truncated disc file: " + full);
            table.push_back({full, a, b});
        }
    }
}

Disc::~Disc() {
    if (handle >= 0) ::close(handle);
}

const DiscFile* Disc::find(const std::string& path) const {
    const auto same = [](const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
        return true;
    };
    for (const DiscFile& f : table)
        if (same(f.path, path)) return &f;
    return nullptr;
}

Bytes Disc::read(const DiscFile& file) const { return read(file.offset, file.length); }

Bytes Disc::read(std::uint64_t offset, std::size_t length) const {
    if (offset > bytes || length > bytes - offset) throw FormatError("the image ends before a file does");
    Bytes out(length);
    std::size_t done = 0;
    while (done < length) {
        const ssize_t n = ::pread(handle, out.data() + done, length - done, off_t(offset + done));
        if (n <= 0) throw FormatError("the image cannot be read");
        done += std::size_t(n);
    }
    return out;
}

} // namespace ww::convert
