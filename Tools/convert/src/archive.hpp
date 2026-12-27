#pragma once
// Yaz0 streams and RARC archives.
#include "bytes.hpp"
#include <string>
#include <vector>

namespace ww::convert {

bool isYaz0(View v);
Bytes yaz0Decode(View v);
Bytes decoded(Bytes b); // The stream's contents, or the bytes themselves when they are not compressed.

struct ArchiveFile {
    std::string folder;     // Name of the folder it lies in ("bdlm", "scls"...)
    std::string type;       // The folder's four-letter type ("BDLM")
    std::string name;
    std::uint16_t id{};
    std::uint8_t attributes{};
    std::uint32_t offset{}; // In the archive
    std::uint32_t length{};
};

struct Archive {
    Bytes bytes;
    std::vector<ArchiveFile> files;
    View data(const ArchiveFile& f) const { return View(bytes).sub(f.offset, f.length); }
};

bool isArchive(View v);
Archive openArchive(Bytes b); // b: a decoded RARC.

} // namespace ww::convert
