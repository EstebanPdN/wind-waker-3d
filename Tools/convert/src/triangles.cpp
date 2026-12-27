#include "triangles.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace ww::convert {
namespace {

constexpr int kCache = 24; // The PICA keeps at least the last 24 vertices

double score(int place, std::size_t left) {
    if (!left) return -1;
    double s = 0;
    if (place >= 0) s = place < 3 ? 0.75 : std::pow(1.0 - double(place - 3) / (kCache - 3), 1.5);
    return s + 2.0 / std::sqrt(double(left)); // Finish a vertex that few triangles still need
}

} // namespace

void optimizeTriangles(std::vector<std::uint32_t>& corners) {
    const std::size_t triangles = corners.size() / 3;
    if (triangles < 3) return;
    struct Vertex { std::vector<std::uint32_t> of; std::size_t left{}; int place = -1; double value{}; };
    std::unordered_map<std::uint32_t, std::uint32_t> number;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> local(corners.size());
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const auto [at, fresh] = number.emplace(corners[i], std::uint32_t(vertices.size()));
        if (fresh) vertices.emplace_back();
        local[i] = at->second;
        vertices[local[i]].of.push_back(std::uint32_t(i / 3));
    }
    for (Vertex& v : vertices) v.left = v.of.size(), v.value = score(-1, v.left);
    std::vector<bool> done(triangles);
    std::vector<std::uint32_t> cache, out;
    out.reserve(corners.size());
    std::size_t scan = 0;
    const auto value = [&](std::uint32_t t) { return vertices[local[3 * t]].value + vertices[local[3 * t + 1]].value + vertices[local[3 * t + 2]].value; };
    for (std::size_t n = 0; n < triangles; ++n) {
        std::uint32_t best = 0;
        double most = -1;
        for (const std::uint32_t v : cache)
            for (const std::uint32_t t : vertices[v].of)
                if (!done[t] && value(t) > most) most = value(t), best = t;
        if (most < 0) {
            while (done[scan]) ++scan;
            best = std::uint32_t(scan);
        }
        done[best] = true;
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t v = local[3 * best + k];
            out.push_back(corners[3 * best + k]);
            --vertices[v].left;
            const auto at = std::find(cache.begin(), cache.end(), v);
            if (at != cache.end()) cache.erase(at);
            cache.insert(cache.begin(), v);
        }
        while (cache.size() > kCache) {
            Vertex& v = vertices[cache.back()];
            v.place = -1;
            v.value = score(-1, v.left);
            cache.pop_back();
        }
        for (std::size_t i = 0; i < cache.size(); ++i) {
            Vertex& v = vertices[cache[i]];
            v.place = int(i);
            v.value = score(v.place, v.left);
        }
    }
    corners = std::move(out);
}

double cacheMisses(const std::vector<std::uint16_t>& corners, unsigned size) {
    std::vector<std::uint16_t> cache;
    std::size_t misses = 0;
    for (const std::uint16_t v : corners) {
        if (std::find(cache.begin(), cache.end(), v) != cache.end()) continue;
        ++misses;
        cache.push_back(v);
        if (cache.size() > size) cache.erase(cache.begin());
    }
    return corners.empty() ? 0 : double(misses) * 3 / double(corners.size());
}

} // namespace ww::convert
