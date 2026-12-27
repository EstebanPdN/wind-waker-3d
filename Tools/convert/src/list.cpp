// Lists the files of the disc, inside archives too.
#include "disc.hpp"
#include "source_files.hpp"
#include <cstdio>
#include <map>
#include <mutex>
#include <string>

namespace ww::convert {

int listFiles(const Disc& disc, const std::string& part) {
    std::mutex lock;
    std::map<std::string, std::string> rows;
    eachFile(disc, [&](const SourceFile& f) {
        if (!part.empty() && f.path.find(part) == std::string::npos) return;
        char text[64];
        std::string magic;
        for (std::size_t i = 0; i < 8 && i < f.data.size; ++i) magic += f.data.data[i] >= 32 && f.data.data[i] < 127 ? char(f.data.data[i]) : '.';
        std::snprintf(text, sizeof text, "%9zu  %-8s  ", f.data.size, magic.c_str());
        const std::lock_guard hold(lock);
        rows[f.path] = text;
    });
    for (const auto& [path, text] : rows) std::printf("%s%s\n", text.c_str(), path.c_str());
    return 0;
}

} // namespace ww::convert
