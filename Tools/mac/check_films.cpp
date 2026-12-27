// Decode every THP picture with the port's decoder, using the packaged files in place.
// No video or audio is exported. This checks picture decoding and the frame chain only.
#include "port/data_file.hpp"
#include "port/film.hpp"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using Byte = std::uint8_t;
using Word = std::uint32_t;
Word be(const Byte* p) {
    return Word(p[0]) << 24 | Word(p[1]) << 16 | Word(p[2]) << 8 | Word(p[3]);
}
void check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
}
void read(std::ifstream& src, void* dest, std::size_t size) {
    check(bool(src.read(static_cast<char*>(dest), std::streamsize(size))), "Incomplete read");
}
void verify(std::ifstream& src, const data_file::Entry& entry, const char* name) {
    src.seekg(entry.offset);
    Byte header[96];
    read(src, header, sizeof header);
    check(!std::memcmp(header, "THP\0", 4) && be(header + 4) == 0x11000, "Unexpected movie format");
    const Word frames = be(header + 20), maxBytes = be(header + 8), end = be(header + 44);
    Word size = be(header + 24), offset = be(header + 40);
    check(frames && maxBytes >= 16 && maxBytes <= 1024 * 1024, "Invalid frame count or buffer");
    check(offset == sizeof header && be(header + 28) == entry.size - offset, "Bad movie extent");
    check(be(header + 32) == 48 && be(header + 48) == 2 && header[52] == 0 && header[53] == 1,
          "Unexpected component layout");
    check(be(header + 68) == film::kDiscWidth && be(header + 72) == film::kDiscHeight, "Unexpected dimensions");
    film::Decoder decoder{};
    film::Picture picture;
    std::vector<Byte> data(maxBytes + 4);
    for (Word i = 0; i < frames; ++i) {
        check(size >= 16 && size <= maxBytes && size <= entry.size - offset, "Frame outside movie");
        read(src, data.data(), size);
        const Word video = be(data.data() + 8), audio = be(data.data() + 12);
        check(video && video <= size - 16 && audio <= size - 16 - video, "Component outside frame");
        if (!decoder.decode(data.data() + 16, video, picture))
            throw std::runtime_error(std::string(name) + " decode failed at frame " + std::to_string(i));
        if (i + 1 == frames) check(offset == end, "Last frame offset mismatch");
        offset += size;
        size = be(data.data());
    }
    check(offset == entry.size, "Trailing bytes after last frame");
    std::cout << name << " decoded " << frames << " frames, " << entry.size << " bytes\n" << std::flush;
}
void package(const char* path) {
    std::ifstream src(path, std::ios::binary | std::ios::ate);
    const auto size = src.tellg();
    src.seekg(0);
    data_file::Header h{};
    read(src, &h, sizeof h);
    check(!std::memcmp(h.magic, data_file::kMagic, 8) && h.version == data_file::kVersion &&
          data_file::validHeader(h, size), "Expected a complete data.waker");
    std::vector<data_file::Entry> rows(h.entries);
    std::vector<char> names(h.nameBytes);
    read(src, rows.data(), rows.size() * sizeof(rows[0]));
    read(src, names.data(), names.size());
    check(data_file::validTable(h, rows.data(), names.data()), "Invalid file table");
    std::cout << std::string(h.disc, 6) << '\n';
    for (const char* name : {"title_loop.thp", "end_st_epilogue.thp"}) {
        int found = 0;
        for (const auto& entry : rows) {
            if ((entry.name & data_file::kFolder) || std::strcmp(names.data() + entry.name, name)) continue;
            ++found;
            verify(src, entry, name);
        }
        check(found == 1, "Missing or ambiguous movie");
    }
}
}
int main(int argc, char** argv) {
    try {
        check(argc > 1, "Pass one or more data.waker paths");
        for (int i = 1; i < argc; ++i) package(argv[i]);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
