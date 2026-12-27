// Writes the file the console reads: the disc's whole table with every file in the port's own form.
#include "disc.hpp"
#include "native_files.hpp"
#include "native_image.hpp"
#include "port/data_file.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string_view>
#include <thread>

namespace ww::convert {

Bytes partsFile(const Disc& disc, ConvertReport& report);

namespace {

bool asItIs(const std::string& path) { // Films and streamed music
    return path.ends_with(".thp") || path.ends_with(".adp") || path.ends_with(".afc") || path.ends_with(".aw");
}

class Writer {
public:
    explicit Writer(const std::string& path) : path_(path), out_(path, std::ios::binary | std::ios::trunc) {
        if (!out_) throw FormatError("cannot write " + path);
    }
    std::uint32_t at() const { return std::uint32_t(at_); }
    void align(std::size_t to) {
        static const char zeros[data_file::kAlign]{};
        if (at_ % to) put(zeros, to - at_ % to);
    }
    void put(const void* p, std::size_t n) {
        out_.write(static_cast<const char*>(p), std::streamsize(n));
        at_ += n;
        if (!out_) throw FormatError("cannot write " + path_ + " (is the disk full?)");
        if (at_ > 0xFFFFFFFFull) throw FormatError("the data file would be larger than a card can hold");
    }
    void rewrite(std::size_t at, const void* p, std::size_t n) {
        out_.seekp(std::streamoff(at));
        out_.write(static_cast<const char*>(p), std::streamsize(n));
        out_.seekp(0, std::ios::end);
        out_.flush();
        if (!out_) throw FormatError("cannot write " + path_);
    }
private:
    std::string path_;
    std::ofstream out_;
    std::size_t at_{};
};

} // namespace

// films: with the two films (more than half of the disc). part: only files whose path holds it, the others stay empty
// (for tests).
int pack(const Disc& disc, const std::string& path, bool films, const std::string& part) {
    const auto start = std::chrono::steady_clock::now();
    const View fst(disc.table_bytes());
    const std::uint32_t count = fst.u32(8);
    const View names = fst.from(std::size_t(count) * 12);
    std::vector<data_file::Entry> entry(count);
    std::string text;
    std::vector<std::pair<std::uint32_t, DiscFile>> files; // Number and place on the disc
    {
        std::size_t next = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t word = fst.u32(i * 12);
            entry[i] = {std::uint32_t(text.size()) | (word >> 24 ? data_file::kFolder : 0), fst.u32(i * 12 + 4), fst.u32(i * 12 + 8)};
            if (i) text += names.text(word & 0xFFFFFF);
            text += '\0';
            if (!(word >> 24)) files.push_back({i, disc.files().at(next++)});
        }
    }
    // The port's own files in a folder at the end.
    const std::uint32_t folder = count;
    ConvertReport report;
    const std::pair<const char*, Bytes> own[]{{"parts.bin", partsFile(disc, report)}};
    entry.push_back({std::uint32_t(text.size()) | data_file::kFolder, 0, std::uint32_t(count + 1 + std::size(own))});
    text += "native", text += '\0';
    for (const auto& f : own) entry.push_back({std::uint32_t(text.size()), 0, 0}), text += f.first, text += '\0';
    entry[0].size = std::uint32_t(entry.size());

    data_file::Header h{};
    std::memcpy(h.magic, data_file::kMagic, 8);
    h.version = 0;                   // Set when everything is written
    std::snprintf(h.disc, sizeof h.disc, "%s", disc.id().c_str());
    h.entries = std::uint32_t(entry.size()), h.entryOffset = sizeof h;
    h.nameBytes = std::uint32_t(text.size()), h.nameOffset = std::uint32_t(sizeof h + entry.size() * sizeof entry[0]);
    h.formatVersion = native::kVersion;
    h.files = std::uint32_t(files.size());
    Writer out(path);
    out.put(&h, sizeof h), out.put(entry.data(), entry.size() * sizeof entry[0]), out.put(text.data(), text.size());

    std::map<std::size_t, std::vector<std::pair<std::uint32_t, std::uint32_t>>> same; // By hash: offset and size
    std::size_t shared = 0, source = 0, failures = 0;
    const auto write = [&](std::uint32_t number, const Bytes& b) {
        const std::size_t key = std::hash<std::string_view>{}({reinterpret_cast<const char*>(b.data()), b.size()});
        static std::map<std::size_t, Bytes> kept;
        for (const auto& [offset, size] : same[key])
            if (size == b.size() && kept.contains(key) && kept[key] == b) {
                entry[number].offset = offset, entry[number].size = size;
                shared += size;
                return;
            }
        out.align(data_file::kAlign);
        entry[number].offset = out.at(), entry[number].size = std::uint32_t(b.size());
        same[key].push_back({out.at(), std::uint32_t(b.size())});
        if (b.size() < 4 << 20) kept.emplace(key, b);
        out.put(b.data(), b.size());
    };
    for (std::size_t i = 0; i < std::size(own); ++i) write(folder + 1 + std::uint32_t(i), own[i].second);

    // Batches in the disc's order, so that what is read together lies together.
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency() * 2 / 3);
    constexpr std::size_t kBatch = 96;
    for (std::size_t first = 0; first < files.size(); first += kBatch) {
        const std::size_t n = std::min(kBatch, files.size() - first);
        std::vector<Bytes> made(n);
        std::vector<std::string> failed(n);
        std::atomic<std::size_t> next{0};
        const auto work = [&] {
            for (std::size_t k; (k = next.fetch_add(1)) < n;) {
                const DiscFile& f = files[first + k].second;
                if (asItIs(f.path) || (!part.empty() && f.path.find(part) == std::string::npos)) continue;
                try {
                    made[k] = nativeFile(f.path, disc.read(f), report);
                } catch (const std::exception& e) { failed[k] = e.what(); }
            }
        };
        std::vector<std::thread> pool;
        for (unsigned t = 1; t < threads; ++t) pool.emplace_back(work);
        work();
        for (std::thread& t : pool) t.join();
        for (std::size_t k = 0; k < n; ++k) {
            const auto& [number, f] = files[first + k];
            source += f.length;
            if (!failed[k].empty()) {
                ++failures;
                std::printf("FAIL %s\n", failed[k].c_str());
                made[k] = disc.read(f);
            }
            const bool wanted = part.empty() || f.path.find(part) != std::string::npos;
            if (wanted && asItIs(f.path) && (films || !f.path.ends_with(".thp"))) {
                out.align(data_file::kAlign);
                entry[number].offset = out.at(), entry[number].size = f.length;
                for (std::uint32_t at = 0; at < f.length;) {
                    const std::uint32_t size = std::min<std::uint32_t>(f.length - at, 16 << 20);
                    const Bytes b = disc.read(std::uint64_t(f.offset) + at, size);
                    out.put(b.data(), b.size());
                    at += size;
                }
            } else if (made[k].empty()) entry[number].offset = 0, entry[number].size = 0;
            else write(number, made[k]);
        }
        std::fprintf(stderr, "\r%3zu %%  %.0f MB", (first + n) * 100 / files.size(), double(out.at()) / 1048576);
    }
    std::fprintf(stderr, "\n");
    out.align(data_file::kAlign);
    if (failures) {
        std::fprintf(stderr, "FAIL: %zu conversion errors, package not finalized\n", failures);
        return 1;
    }
    if (films && part.empty()) {
        h.reserved[0] = data_file::kComplete;
        h.reserved[1] = data_file::sum(entry.data(), h.entries);
    }
    h.version = data_file::kVersion, h.size = out.at();
    out.rewrite(sizeof h, entry.data(), entry.size() * sizeof entry[0]);
    out.rewrite(0, &h, sizeof h);
    report.print();
    const ImageTotals t = imageTotals();
    std::printf("different images %zu, %.1f MB became %.1f MB\n%s", t.images, double(t.sourceBytes) / 1048576, double(t.bytes) / 1048576, t.text.c_str());
    std::printf("%zu files of the disc, %.1f MB became %.1f MB (%.1f MB shared) in %.0f s\n", files.size(), double(source) / 1048576, double(out.at()) / 1048576, double(shared) / 1048576,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    std::printf("%s: %zu failures\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}

} // namespace ww::convert
