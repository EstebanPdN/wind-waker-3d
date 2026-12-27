#pragma once
// The look compiler: turns a material's colour program into PICA combiner stages.
//
// The disc describes a surface's colour as up to sixteen steps, each d +- mix(a, b, c). The PICA has six stages
// with other operations, three images, one constant colour a stage and one spare register. The compiler reads the
// steps as one expression, simplifies it, and searches for the shortest list of stages that computes it.
#include "model_file.hpp"
#include "render/native_format.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ww::convert {

// What a look depends on. Two materials with equal programs share one look; their colours are parameters.
struct Program {
    struct Step {
        Stage stage;
        std::uint8_t map = 0xFF, coordinate = 0xFF;     // Image and coordinate read, 0xFF none
        bool raster{};                                  // Reads colour channel 0 (else its raster colour is black)
        std::uint8_t konstColor{}, konstAlpha{};
        std::array<std::uint8_t, 4> texture{0, 1, 2, 3}, rasterPart{0, 1, 2, 3}; // Component swaps
        bool warped{};
    };
    std::vector<Step> steps;
    // Two images read at one coordinate, one for its colour and one for its alpha, are one image of the port:
    // the second map's alpha is put into the first map's image. Only where a program reads more than three.
    struct Merge { std::uint8_t color, alpha; };
    std::vector<Merge> merges;
    bool fixedColor{}, fixedAlpha{};                    // The raster value is the material colour itself
    bool alphaMatters = true;                           // Tested, or blended with
    bool fogged{};
    std::string key() const;                            // Equal for equal programs
};
Program programOf(const Material& m);
Program withoutLastStage(const Program& p);             // For the edge light of the toon materials
bool compares(const Program& p);                        // Has a step that is all or nothing

struct CompiledLook {
    native::Look look{};
    std::string problem;                                // Empty, or what could not be expressed
    unsigned effort{};                                  // Search steps, for the report
};
CompiledLook compileLook(const Program& p);

// ---- Checks: the source's integer arithmetic against the PICA's ----

struct Sample {                                         // One pixel's inputs
    std::array<std::array<std::uint8_t, 4>, 8> image{}; // By map and coordinate: see sampleIndex
    std::array<std::uint8_t, 4> raster{};
    std::uint8_t fog{};                                 // 0 none, 255 all
};
struct Colors {                                         // A material's colours
    std::array<std::array<std::int16_t, 4>, 4> reg{};
    std::array<std::array<std::uint8_t, 4>, 4> konst{};
    std::array<std::uint8_t, 4> material{}, ambient{}, fog{};
};
// The images a program reads, as pairs of map and coordinate in the order of first use.
std::vector<std::pair<std::uint8_t, std::uint8_t>> imagesOf(const Program& p);

std::array<int, 4> sourceColor(const Program& p, const Colors& c, const Sample& s);
std::array<int, 4> picaColor(const Program& p, const native::Look& look, const Colors& c, const Sample& s);

// Mean difference between the two over random colours and pixels, in steps of 255.
double lookError(const Program& p, const native::Look& look, int samples);

// The parameter table of a look for given colours. The console calls the same function (render/parameters.hpp).
std::array<std::uint8_t, native::P_Count> parametersOf(const native::Look& look, const Colors& c);

} // namespace ww::convert
