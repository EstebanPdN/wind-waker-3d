// Which images can stand in one place of a material? The game swaps them with texture pattern animations (BTP) and
// material tables (BMT). A look reads the alpha of a grey image from its red; this lists the places where an image
// with an alpha of its own can follow a grey one.
#include "disc.hpp"
#include "image.hpp"
#include "look.hpp"
#include "model_file.hpp"
#include "source_files.hpp"
#include <cstdio>
#include <map>
#include <mutex>
#include <set>

namespace ww::convert {
namespace {

struct Known {
    std::string path, archive;
    std::map<std::string, std::array<std::uint16_t, 8>> images;   // By material name
    std::map<std::string, std::vector<Program::Merge>> merges;    // Images the port stores as one
    std::vector<std::uint8_t> formats;                            // Of the images
};
struct Pattern {
    std::string path, archive;
    std::map<std::pair<std::string, unsigned>, std::set<std::uint16_t>> shown;
};

bool isGrey(std::uint8_t f) { return f == src::I4 || f == src::I8; }

Known known(const SourceFile& f, const Model& m) {
    Known k{f.path, f.archive, {}, {}, {}};
    for (const Material& t : m.materials) {
        k.images.emplace(t.name, t.images);
        if (auto merges = programOf(t).merges; !merges.empty()) k.merges.emplace(t.name, std::move(merges));
    }
    for (const Image& t : m.images) k.formats.push_back(isGrey(t.format) && !(t.name.starts_with("ZA") || t.name.starts_with("ZB")));
    return k;
}

Pattern pattern(const SourceFile& f) {
    Pattern p{f.path, f.archive, {}};
    const View b = f.data.from(0x20);
    if (!b.starts("TPT1")) return p;
    const std::size_t table = b.u32(0x10), values = b.u32(0x14), names = b.u32(0x1C);
    const std::uint16_t count = b.u16(0x0C);
    for (std::uint16_t i = 0; i < count; ++i) {
        const std::string name = b.from(names).text(b.u16(names + 4 + i * 4u + 2));
        const std::uint16_t frames = b.u16(table + i * 8u), first = b.u16(table + i * 8u + 2);
        const unsigned slot = b.u8(table + i * 8u + 4);
        for (std::uint16_t k = 0; k < frames; ++k) p.shown[{name, slot}].insert(b.u16(values + (std::size_t(first) + k) * 2));
    }
    return p;
}

} // namespace

int checkSwaps(const Disc& disc) {
    std::mutex lock;
    std::vector<Known> models, tables;
    std::vector<Pattern> patterns;
    eachFile(disc, [&](const SourceFile& f) {
        if (isModel(f.data)) {
            Known k = known(f, readModel(f.data));
            const std::lock_guard hold(lock);
            models.push_back(std::move(k));
        } else if (isMaterialTable(f.data)) {
            Known k = known(f, readTable(f.data));
            const std::lock_guard hold(lock);
            tables.push_back(std::move(k));
        } else if (f.data.starts("J3D1btp1")) {
            Pattern p = pattern(f);
            const std::lock_guard hold(lock);
            patterns.push_back(std::move(p));
        }
    });
    std::printf("%zu models, %zu tables, %zu patterns\n", models.size(), tables.size(), patterns.size());

    // A pattern fits a model when the model has all its materials.
    std::set<std::string> lines;
    std::size_t fits = 0, alone = 0;
    for (const Pattern& p : patterns) {
        bool any = false;
        for (const auto* list : {&models, &tables})
            for (const Known& m : *list) {
                bool all = !p.shown.empty();
                for (const auto& [where, shown] : p.shown) all = all && m.images.contains(where.first) && *shown.rbegin() < m.formats.size();
                if (!all) continue;
                any = true;
                ++fits;
                for (const auto& [where, shown] : p.shown) {
                    const std::uint16_t own = where.second < 8 ? m.images.at(where.first)[where.second] : 0xFFFF;
                    bool grey = false, other = false;
                    if (own < m.formats.size()) (m.formats[own] ? grey : other) = true;
                    for (const auto i : shown) (m.formats[i] ? grey : other) = true;
                    if (const auto at = m.merges.find(where.first); at != m.merges.end())
                        for (const auto& e : at->second)
                            if (e.color == where.second || e.alpha == where.second) lines.insert("pattern on a merged image: " + m.path + " " + where.first + " slot " + std::to_string(where.second));
                    if (grey && other) lines.insert("pattern on " + m.path + " " + where.first + " slot " + std::to_string(where.second));
                }
            }
        alone += !any;
    }
    std::printf("patterns that fit no model %zu, pairs %zu\n", alone, fits);
    // A table's materials with a model's images and the other way round.
    std::size_t pairs = 0;
    for (const Known& t : tables)
        for (const Known& m : models) {
            if (t.archive != m.archive) continue;
            bool some = false;
            for (const auto& [name, images] : t.images) some = some || m.images.contains(name);
            if (!some) continue;
            ++pairs;
            const auto compare = [&](const Known& materials, const Known& images, const char* how) {
                for (const auto& [name, use] : materials.images)
                    for (std::size_t i = 0; i < 8; ++i) {
                        if (use[i] == 0xFFFF) continue;
                        if (use[i] >= images.formats.size()) { lines.insert(std::string(how) + ": image " + std::to_string(use[i]) + " of " + std::to_string(images.formats.size()) + " missing: " + materials.path + " " + name + " with " + images.path); continue; }
                        const bool a = use[i] < materials.formats.size() ? materials.formats[use[i]] : false, b = images.formats[use[i]];
                        if (a != b) lines.insert(std::string(how) + ": " + materials.path + " " + name + " slot " + std::to_string(i) + " with " + images.path + (use[i] < materials.formats.size() ? "" : " (table without images, the model's is grey)"));
                    }
            };
            if (!t.images.empty()) compare(t, m, "material of a table, images of the model");
            if (!t.formats.empty()) compare(m, t, "material of the model, images of a table");
        }
    std::printf("table and model pairs %zu\nplaces where a grey image and another kind can stand: %zu\n", pairs, lines.size());
    for (const std::string& l : lines) std::printf("%s\n", l.c_str());
    return 0;
}

} // namespace ww::convert
