#pragma once
// The GameCube disc image: its file table and its files.
#include "bytes.hpp"
#include <cstdio>
#include <string>
#include <vector>

namespace ww::convert {

struct DiscFile {
    std::string path;       // "/res/Object/Link.arc"
    std::uint32_t offset{};
    std::uint32_t length{};
};

class Disc {
public:
    explicit Disc(const std::string& path);
    ~Disc();
    Disc(const Disc&) = delete;
    Disc& operator=(const Disc&) = delete;

    const std::vector<DiscFile>& files() const { return table; }
    const DiscFile* find(const std::string& path) const; // Letter case is ignored, as the disc's own lookup does.
    Bytes read(const DiscFile& file) const;
    Bytes read(std::uint64_t offset, std::size_t length) const; // Safe from several threads.
    const std::string& id() const { return gameId; }
    const Bytes& table_bytes() const { return fst; } // As it is on the disc

private:
    int handle = -1;
    std::uint64_t bytes{};
    std::string gameId;
    Bytes fst;
    std::vector<DiscFile> table;
};

} // namespace ww::convert
