// Lists the disc's single images (BTI): the files menus, maps and effects draw by hand. Can also write them as TGA
// files, one for each level, to look at.
#include "disc.hpp"
#include "image.hpp"
#include "native_files.hpp"
#include "source_files.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>

namespace ww::convert {

namespace {

void writeTga(const std::filesystem::path& path, const Pixels& p) {
    std::vector<std::uint8_t> out{0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, std::uint8_t(p.width), std::uint8_t(p.width >> 8), std::uint8_t(p.height), std::uint8_t(p.height >> 8), 32, 0x28};
    for (const Color8& c : p.at) out.insert(out.end(), {c.b, c.g, c.r, c.a});
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
}

} // namespace

int listImages(const Disc& disc, const std::string& part, const std::string& folder) {
    struct Row { std::string first; std::size_t files{}; };
    std::mutex lock;
    std::map<std::string, Row> rows; // By name and header; the same image lies in many archives
    std::size_t files = 0;
    eachFile(disc, [&](const SourceFile& f) {
        if (!f.name.ends_with(".bti") || (!part.empty() && f.path.find(part) == std::string::npos)) return;
        const Image t = readImage(f.data, 0, f.name);
        std::uint64_t h = 1469598103934665603ull;
        for (const auto* b : {&t.pixels, &t.palette})
            for (const auto v : *b) h = (h ^ v) * 1099511628211ull;
        static const char* const wrap[]{"clamp", "repeat", "mirror", "?"};
        static const char* const paletteName[]{"IA8", "RGB565", "RGB5A3", "?"};
        // What the file takes in the port: the game reads many of them into places of a fixed size.
        ConvertReport report;
        const std::size_t bytes = nativeFile(f.path, Bytes(f.data.data, f.data.data + f.data.size), report).size();
        char text[256];
        std::snprintf(text, sizeof text, "%-26s %6zu %6zu bytes  %-7s %4ux%-4u %-6s %-6s min %u mag %u  levels %u  alpha %u  %-6s %3zu  %016llx", f.name.c_str(), f.data.size, bytes, formatName(t.format),
                      t.width, t.height, wrap[std::min<unsigned>(t.wrapS, 3)], wrap[std::min<unsigned>(t.wrapT, 3)], t.minFilter, t.magFilter, unsigned(t.levels),
                      t.alphaKind, usesPalette(t.format) ? paletteName[std::min<unsigned>(t.paletteFormat, 3)] : "-", t.palette.size() / 2, static_cast<unsigned long long>(h));
        const std::lock_guard hold(lock);
        ++files;
        Row& r = rows[text];
        if (!r.files && !folder.empty()) {
            for (unsigned level = 0; level < std::max<unsigned>(1, t.levels); ++level)
                writeTga(std::filesystem::path(folder) / (f.name + (level ? "-" + std::to_string(level) : "") + ".tga"), decode(t, level));
        }
        if (!r.files++ || f.path < r.first) r.first = f.path;
    });
    for (const auto& [text, r] : rows) std::printf("%s  %3zu  %s\n", text.c_str(), r.files, r.first.c_str());
    std::printf("%zu files, %zu different\n", files, rows.size());
    return 0;
}

} // namespace ww::convert
