#pragma once
// Walks everything the disc holds: plain files, archives, compressed or not.
#include "archive.hpp"
#include "disc.hpp"
#include <functional>
#include <string>

namespace ww::convert {

struct SourceFile {
    std::string path;       // "/res/Object/Link.arc:bdlm/cl.bdl", or the disc path of a plain file
    std::string archive;    // "/res/Object/Link.arc", empty for a plain file
    std::string folder;     // Folder in the archive
    std::string name;
    std::uint16_t id{};
    View data;              // Decoded; valid during the call only
};

// Calls visit for every file, from several threads at once when threads > 1. The order is not fixed then.
void eachFile(const Disc& disc, const std::function<void(const SourceFile&)>& visit, unsigned threads = 0);

} // namespace ww::convert
