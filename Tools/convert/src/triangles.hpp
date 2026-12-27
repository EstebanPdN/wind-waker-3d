#pragma once
#include <cstdint>
#include <vector>

namespace ww::convert {

// Puts triangles (three vertex numbers each) in an order that uses the vertices the GPU has just worked out.
// Tom Forsyth, "Linear-Speed Vertex Cache Optimisation".
void optimizeTriangles(std::vector<std::uint32_t>& corners);

// Vertices worked out per triangle with a cache of the last `size` vertices, for the report.
double cacheMisses(const std::vector<std::uint16_t>& corners, unsigned size);

} // namespace ww::convert
