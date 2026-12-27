#include "source_files.hpp"
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>

namespace ww::convert {
namespace {

void visitArchive(const std::string& path, Bytes bytes, const std::function<void(const SourceFile&)>& visit) {
    const Archive archive = openArchive(std::move(bytes));
    for (const ArchiveFile& f : archive.files) {
        const View raw = archive.data(f);
        const std::string inner = path + ":" + f.folder + "/" + f.name;
        Bytes unpacked;
        View v = raw;
        if (isYaz0(raw)) {
            unpacked = yaz0Decode(raw);
            v = unpacked;
        }
        if (isArchive(v)) visitArchive(inner, Bytes(v.data, v.data + v.size), visit);
        else visit({inner, path, f.folder, f.name, f.id, v});
    }
}

} // namespace

void eachFile(const Disc& disc, const std::function<void(const SourceFile&)>& visit, unsigned threads) {
    if (!threads) threads = std::max(1u, std::thread::hardware_concurrency() / 2);
    std::atomic<std::size_t> next{0};
    std::mutex lock;
    std::exception_ptr failure;
    const auto work = [&] {
        for (;;) {
            const std::size_t i = next.fetch_add(1);
            if (i >= disc.files().size()) return;
            const DiscFile& f = disc.files()[i];
            try {
                // Films and streamed music hold nothing to convert.
                if (f.path.ends_with(".thp") || f.path.ends_with(".adp") || f.path.ends_with(".afc") || f.path.ends_with(".aw")) continue;
                Bytes b = decoded(disc.read(f));
                if (isArchive(b)) visitArchive(f.path, std::move(b), visit);
                else visit({f.path, "", "", f.path.substr(f.path.rfind('/') + 1), 0, b});
            } catch (const std::exception& e) {
                const std::lock_guard hold(lock);
                if (!failure) failure = std::make_exception_ptr(FormatError(f.path + ": " + e.what()));
                next = disc.files().size();
                return;
            }
        }
    };
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
    if (failure) std::rethrow_exception(failure);
}

} // namespace ww::convert
