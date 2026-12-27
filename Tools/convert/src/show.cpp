// Prints one model of the disc, for reading by a person.
#include "disc.hpp"
#include "image.hpp"
#include "model_file.hpp"
#include "source_files.hpp"
#include <cstdio>

namespace ww::convert {

std::string describeProgram(const Material& m);

int showModel(const Disc& disc, const std::string& path) {
    eachFile(disc, [&](const SourceFile& f) {
        if (!isModel(f.data) || f.path.find(path) == std::string::npos) return;
        const Model m = readModel(f.data);
        std::printf("%s: %zu joints, %zu shapes, %zu materials, %zu images, %zu matrices, %zu envelopes\n", f.path.c_str(), m.joints.size(), m.shapes.size(), m.materials.size(), m.images.size(), m.drawMatrices.size(), m.envelopes.size());
        for (std::size_t i = 0; i < m.shapes.size(); ++i) {
            const Shape& s = m.shapes[i];
            std::size_t corners = 0;
            for (const Packet& p : s.packets) corners += p.corners.size();
            std::printf("  shape %zu: kind %d, packets %zu, corners %zu, attributes", i, s.matrixKind, s.packets.size(), corners);
            for (const VertexUse& u : s.uses) std::printf(" %u", u.attribute);
            std::printf("\n");
        }
        for (const Image& t : m.images)
            std::printf("  image %s: %s %dx%d levels %d wrap %d,%d filter %d,%d alpha %d\n", t.name.c_str(), formatName(t.format), t.width, t.height, t.levels, t.wrapS, t.wrapT, t.minFilter, t.magFilter, t.alphaKind);
        for (const Material& t : m.materials) {
            std::printf("  material %s: mode %d cull %d blend %d,%d,%d depth %d,%d,%d alpha test %d %d op %d %d %d fog %d early %d\n    %s\n", t.name.c_str(), t.mode, t.cull, t.blend.mode, t.blend.source, t.blend.destination, t.depth.test, t.depth.compare, t.depth.write,
                        t.alphaTest.compare0, t.alphaTest.reference0, t.alphaTest.op, t.alphaTest.compare1, t.alphaTest.reference1, t.fog.type, t.depthBeforeTexture, describeProgram(t).c_str());
            for (std::size_t c = 0; c < 2; ++c) std::printf("    channel %zu: lit %d material %d mask %d diffuse %d attenuation %d ambient %d\n", c, t.channel[c].lit, t.channel[c].materialSource, t.channel[c].lightMask, t.channel[c].diffuse, t.channel[c].attenuation, t.channel[c].ambientSource);
            for (std::size_t c = 0; c < 4; ++c) std::printf("    C%zu %d %d %d %d  K%zu %d %d %d %d\n", c, t.registers[c].r, t.registers[c].g, t.registers[c].b, t.registers[c].a, c, t.konst[c].r, t.konst[c].g, t.konst[c].b, t.konst[c].a);
            for (std::size_t c = 0; c < t.coordinates.size(); ++c) {
                std::printf("    coordinate %zu: type %d source %d matrix %d", c, t.coordinates[c].type, t.coordinates[c].source, t.coordinates[c].matrix);
                const std::size_t n = std::size_t(t.coordinates[c].matrix - 30) / 3;
                if (t.coordinates[c].matrix != 60 && n < 8 && t.matrices[n]) {
                    const TextureMatrix& x = *t.matrices[n];
                    std::printf(" (projection %d info %d center %g %g %g scale %g %g rotation %d move %g %g)", x.projection, x.info, x.center.x, x.center.y, x.center.z, x.scaleS, x.scaleT, x.rotation, x.translationS, x.translationT);
                }
                std::printf("\n");
            }
            std::printf("    images");
            for (const auto i : t.images) std::printf(" %d", i == 0xFFFF ? -1 : int(i));
            std::printf("\n");
        }
    }, 1);
    return 0;
}

} // namespace ww::convert
