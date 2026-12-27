#include "port/parts.hpp"

#include "dolphin/os.h"

#include <cstring>

namespace parts {
namespace {

const native::Parts* gFile;

constexpr native::Model kNothing{};
native::Image gWhite;               // Without pixels: the renderer shows white

const void* find(const char* name) {
    if (gFile) {
        const auto* part = reinterpret_cast<const native::Part*>(gFile + 1);
        for (unsigned i = 0; i < gFile->count; ++i)
            if (!std::strncmp(part[i].name, name, sizeof part[i].name)) return reinterpret_cast<const char*>(gFile) + part[i].offset;
    }
    OSReport("The file of small drawings has no \"%s\".\n", name);
    return nullptr;
}

} // namespace

bool use(const void* file, std::size_t size) {
    const auto* f = static_cast<const native::Parts*>(file);
    if (size < sizeof *f || f->magic != native::kPartsMagic || f->version != native::kVersion || f->size > size) return false;
    const auto* entries = reinterpret_cast<const native::Part*>(f + 1);
    const auto start = sizeof *f + f->count * sizeof *entries;
    if (!f->count || start > f->size) return false;
    for (unsigned i = 0; i < f->count; ++i) {
        const auto& part = entries[i];
        if (!std::memchr(part.name, 0, sizeof part.name) || part.offset < start ||
            part.offset >= f->size || part.offset % native::kGpuAlign) return false;
    }
    gFile = f;
    return true;
}

const native::Model& model(const char* name) {
    const auto* m = static_cast<const native::Model*>(find(name));
    return m && m->magic == native::kModelMagic ? *m : kNothing;
}

const native::Image* image(const char* name) {
    if (const auto* t = static_cast<const native::Image*>(find(name))) return t;
    gWhite.width = gWhite.height = 8;
    gWhite.widthLog2 = gWhite.heightLog2 = 3;
    gWhite.levels = 1;
    return &gWhite;
}

const void* data(const char* name) { return find(name); }

} // namespace parts
