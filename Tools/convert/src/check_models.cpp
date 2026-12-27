// Converts every model, material table and image of the disc in memory and checks the results.
#include "disc.hpp"
#include "image.hpp"
#include "model_file.hpp"
#include "native_image.hpp"
#include "native_model.hpp"
#include "source_files.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace ww::convert {
namespace {

// Reads a converted file the way the console does and throws at the first place that leads outside.
class Reader {
public:
    explicit Reader(const Bytes& b) : b_(b) {}
    template <class T> const T* at(std::uint32_t offset, std::size_t count, const char* what) const {
        if (offset % alignof(T)) throw FormatError(std::string(what) + " is not aligned");
        if (std::size_t(offset) + count * sizeof(T) > b_.size()) throw FormatError(std::string(what) + " ends outside of the file");
        return reinterpret_cast<const T*>(b_.data() + offset);
    }
    void names(std::uint32_t offset, std::size_t count, const char* what) const {
        const auto* p = at<std::uint8_t>(offset, 4 + 4 * count, what);
        if (std::size_t(p[0] << 8 | p[1]) != count) throw FormatError(std::string(what) + " has another number of names");
        for (std::size_t i = 0; i < count; ++i) {
            std::size_t s = offset + std::size_t(p[4 + i * 4 + 2] << 8 | p[4 + i * 4 + 3]);
            while (s < b_.size() && b_[s]) ++s;
            if (s >= b_.size()) throw FormatError(std::string(what) + ": a name without an end");
        }
    }
private:
    const Bytes& b_;
};

void checkImages(const Reader& r, std::uint32_t offset, std::size_t count, std::uint32_t gpuStart) {
    const auto* image = r.at<native::Image>(offset, count, "images");
    for (std::size_t i = 0; i < count; ++i) {
        const native::Image& t = image[i];
        const std::uint32_t data = std::uint32_t(std::int32_t(offset + i * sizeof(native::Image)) + t.data);
        r.at<std::uint8_t>(data, t.dataSize, "pixels");
        if (data % native::kGpuAlign) throw FormatError("pixels are not aligned");
        if (data < gpuStart) throw FormatError("pixels in front of the GPU's part");
        if (t.widthLog2 < 3 || t.widthLog2 > 10 || t.heightLog2 < 3 || t.heightLog2 > 10) throw FormatError("an image size the GPU does not have");
        std::size_t size = 0;
        for (unsigned level = 0; level < t.levels; ++level) size += (std::size_t(1) << (t.widthLog2 + t.heightLog2 - 2 * level)) * native::bitsPerPixel(t.format) / 8;
        if (size != t.dataSize) throw FormatError("an image with another size than its levels");
        if ((std::min(t.widthLog2, t.heightLog2) - (t.levels - 1)) < 3) throw FormatError("an image level under 8 texels");
    }
}

void checkMaterials(const Reader& r, std::uint32_t offset, std::size_t count, std::size_t images) {
    const auto* material = r.at<native::Material>(offset, count, "materials");
    for (std::size_t i = 0; i < count; ++i) {
        const native::Material& t = material[i];
        for (const std::uint32_t l : {t.look, t.shortLook}) {
            if (!l) continue;
            const auto& look = *r.at<native::Look>(l, 1, "look");
            if (look.stageCount > 6 || !look.stageCount || look.derivedCount > 12) throw FormatError("a look with a wrong number of stages");
            for (unsigned u = 0; u < 3; ++u) {
                // A table without images is for a model that brings them.
                if (look.unit[u] < 8 && images && t.image[look.unit[u]] >= images) throw FormatError("a look with an image that is not there");
                if (look.coordinate[u].matrix != 0xFF && (look.coordinate[u].matrix >= 8 || !t.matrix[look.coordinate[u].matrix])) throw FormatError("a look with a matrix that is not there");
            }
            for (unsigned s = 0; s < look.stageCount; ++s)
                for (const std::uint8_t p : look.stage[s].constant)
                    if (p >= native::P_Dim) throw FormatError("a look with an unknown parameter");
        }
        for (const std::uint32_t m : t.matrix)
            if (m) r.at<native::TextureMatrix>(m, 1, "texture matrix");
        if (t.warpMatrix) r.at<native::WarpMatrix>(t.warpMatrix, 3, "warp matrices");
    }
}

void checkTable(const Bytes& b) {
    const Reader r(b);
    const auto& h = *r.at<native::Table>(0, 1, "head");
    if (h.magic != native::kTableMagic || h.size != b.size()) throw FormatError("wrong head");
    checkMaterials(r, h.materials, h.materialCount, h.imageCount);
    r.at<std::uint16_t>(h.materialIds, h.materialCount, "material numbers");
    r.names(h.materialNames, h.materialCount, "material names");
    checkImages(r, h.images, h.imageCount, h.gpuStart);
    r.names(h.imageNames, h.imageCount, "image names");
}

// What the vertex program has to do for a model, for the report: "lit | r g b a | units", with the vertices it runs for.
void countVertexWork(const Bytes& b, const Model& m, ConvertReport& report) {
    static const char* const names[]{"-", "tex0", "tex1", "position", "normal", "light", "fog", "constant"};
    const Reader r(b);
    const auto& h = *r.at<native::Model>(0, 1, "head");
    const auto* material = r.at<native::Material>(h.materials, h.materialCount, "materials");
    const auto* shape = r.at<native::Shape>(h.shapes, h.shapeCount, "shapes");
    int current = -1;
    for (const Node& n : m.nodes) {
        if (n.type == 0x11) current = n.value;
        if (n.type != 0x12 || current < 0 || !material[current].look) continue;
        const auto& look = *r.at<native::Look>(material[current].look, 1, "look");
        std::string k = look.flags & native::LookLit ? "lit " : "    ";
        if (material[current].channel[0] & 2) k += "vertex "; else k += "fixed  ";
        for (int c = 0; c < 4; ++c) k += look.high[c] == look.low[c] ? '-' : "rgba1"[look.select[c]];
        k += look.flags & native::LookFogInPrimary ? " fog " : "     ";
        for (unsigned u = 0; u < 3; ++u) {
            const auto& c = look.coordinate[u];
            if (look.unit[u] == native::U_None) continue;
            k += std::string(names[unsigned(c.generator)]) + (c.matrix != 0xFF ? "*M" : "") + (c.projective ? "/q " : " ");
        }
        report.count("vertex work, shapes:   " + k);
        report.count("vertex work, vertices: " + k, shape[n.value].vertexCount);
    }
}

// Also compares the triangles with the source: the same number, the same corners (as a sum over all of them that
// does not depend on their order), and each with the direction it had.
void checkModel(const Bytes& b, const Model& m) {
    const Reader r(b);
    const auto& h = *r.at<native::Model>(0, 1, "head");
    if (h.magic != native::kModelMagic || h.size != b.size()) throw FormatError("wrong head");
    checkMaterials(r, h.materials, h.materialCount, h.imageCount);
    r.at<std::uint16_t>(h.materialIds, h.materialCount, "material numbers");
    r.names(h.materialNames, h.materialCount, "material names");
    checkImages(r, h.images, h.imageCount, h.gpuStart);
    r.names(h.imageNames, h.imageCount, "image names");
    r.at<native::Joint>(h.joints, h.jointCount, "joints");
    r.names(h.jointNames, h.jointCount, "joint names");
    r.at<std::uint8_t>(h.drawMatrixKinds, h.drawMatrixCount, "matrix kinds");
    r.at<std::uint16_t>(h.drawMatrixNumbers, h.drawMatrixCount, "matrix numbers");
    const auto* shape = r.at<native::Shape>(h.shapes, h.shapeCount, "shapes");
    std::size_t groups = 0;
    for (std::size_t i = 0; i < h.shapeCount; ++i) groups += shape[i].groupCount;
    const auto* group = r.at<native::Group>(h.groups, groups, "groups");
    for (std::size_t i = 0; i < h.shapeCount; ++i) {
        const native::Shape& s = shape[i];
        if (s.joint >= h.jointCount) throw FormatError("a shape whose joint is not there");
        if (s.vertices < h.gpuStart || s.indices < h.gpuStart || s.vertices % 16 || s.indices % 16) throw FormatError("a mesh outside of the GPU's part");
        const auto* vertex = r.at<std::uint8_t>(s.vertices, std::size_t(s.vertexCount) * s.stride, "vertices");
        const auto* index = r.at<std::uint16_t>(s.indices, s.indexCount, "indices");
        std::uint32_t next = 0;
        for (std::size_t g = s.firstGroup; g < std::size_t(s.firstGroup) + s.groupCount; ++g) {
            const native::Group& q = group[g];
            if (q.firstIndex != next || q.indexCount % 3 || !q.indexCount) throw FormatError("groups that do not follow each other");
            next += q.indexCount;
            const auto* matrix = r.at<std::uint16_t>(h.matrixTable + 2u * q.firstMatrix, q.matrixCount, "matrix table");
            if (!q.matrixCount || q.matrixCount > native::kGroupMatrices) throw FormatError("a group with a wrong number of matrices");
            for (unsigned k = 0; k < q.matrixCount; ++k)
                if (matrix[k] >= h.jointCount + h.envelopeCount) throw FormatError("a group with a matrix that is not there");
            for (std::uint32_t k = q.firstIndex; k < q.firstIndex + q.indexCount; ++k) {
                if (index[k] >= s.vertexCount) throw FormatError("an index outside of the vertices");
                if (s.flags & native::ShapeSkin) {
                    std::int16_t number;
                    std::memcpy(&number, vertex + std::size_t(index[k]) * s.stride + 18, 2);
                    if (number < 0 || number % 3 || number / 3 >= q.matrixCount) throw FormatError("a vertex with a matrix that is not there");
                }
            }
        }
        if (next != s.indexCount) throw FormatError("triangles outside of the groups");
        const auto inside = [&](std::uint32_t from, std::uint32_t count, const float* center, const float* extent) {
            for (std::uint32_t k = from; k < from + count; ++k) {
                float p[3];
                std::memcpy(p, vertex + std::size_t(index[k]) * s.stride, 12);
                for (unsigned c = 0; c < 3; ++c)
                    if (std::fabs(p[c] - center[c]) > extent[c] + 1e-3f * (1 + extent[c])) return false;
            }
            return true;
        };
        static constexpr float zero[3]{};
        const bool boxed = s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0;
        if (boxed && s.matrixKind != 0) throw FormatError("a shape whose box does not fit its kind");
        if (boxed && !inside(0, s.indexCount, zero, s.extent)) throw FormatError("a vertex outside of the shape's box");
        const auto* cluster = r.at<native::Cluster>(h.clusters, s.firstCluster + std::size_t(s.clusterCount), "clusters");
        next = 0;
        for (std::size_t c = s.firstCluster; c < std::size_t(s.firstCluster) + s.clusterCount; ++c) {
            if (cluster[c].firstIndex != next || !cluster[c].indexCount || cluster[c].indexCount % 3 || cluster[c].indexCount > 3 * native::kClusterTriangles) throw FormatError("clusters that do not follow each other");
            if (!inside(next, cluster[c].indexCount, cluster[c].center, cluster[c].extent)) throw FormatError("a vertex outside of its cluster's box");
            next += cluster[c].indexCount;
        }
        if (s.clusterCount && next != s.indexCount) throw FormatError("triangles outside of the clusters");
    }

    // The source's triangles.
    const VertexFormat* f = m.format(src::Position);
    if (!f || f->number != src::F32) return;
    const auto place = [&](std::uint16_t i) { return Vec3{m.arrays[0].f32(i * 12u), m.arrays[0].f32(i * 12u + 4), m.arrays[0].f32(i * 12u + 8)}; };
    struct Sum { double area[3]{}, whole{}; std::size_t count{}; };
    const auto addTo = [](Sum& to, const Vec3& a, const Vec3& b, const Vec3& c) {
        const double u[3]{double(b.x) - a.x, double(b.y) - a.y, double(b.z) - a.z}, v[3]{double(c.x) - a.x, double(c.y) - a.y, double(c.z) - a.z};
        const double n[3]{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        const double w = 1 + 1e-3 * (a.x + b.x + c.x) + 2e-3 * (a.y + b.y + c.y) + 3e-3 * (a.z + b.z + c.z);
        for (int k = 0; k < 3; ++k) to.area[k] += n[k] * w, to.whole += std::fabs(n[k] * w);
        ++to.count;
    };
    for (std::size_t i = 0; i < h.shapeCount && i < m.shapes.size(); ++i) {
        Sum is, was;
        const native::Shape& s = shape[i];
        const auto* index = r.at<std::uint16_t>(s.indices, s.indexCount, "indices");
        const auto corner = [&](std::uint32_t k) {
            float p[3];
            std::memcpy(p, b.data() + s.vertices + std::size_t(index[k]) * s.stride, 12);
            return Vec3{p[0] + s.origin[0], p[1] + s.origin[1], p[2] + s.origin[2]};
        };
        for (std::uint32_t k = 0; k + 2 < s.indexCount; k += 3) addTo(is, corner(k), corner(k + 1), corner(k + 2));
        for (const Packet& p : m.shapes[i].packets)
            for (const Primitive& q : p.primitives) {
                const auto at = [&](std::uint32_t k) { return place(p.corners[q.first + k].index[src::Position]); };
                if (q.kind == src::Strip)
                    for (std::uint32_t k = 0; k + 2 < q.count; ++k) (k & 1) ? addTo(was, at(k + 1), at(k), at(k + 2)) : addTo(was, at(k), at(k + 1), at(k + 2));
                else if (q.kind == src::Fan)
                    for (std::uint32_t k = 1; k + 1 < q.count; ++k) addTo(was, at(0), at(k), at(k + 1));
            }
        double difference = 0;
        for (int k = 0; k < 3; ++k) difference = std::max(difference, std::fabs(was.area[k] - is.area[k]));
        if (difference > 1e-5 * was.whole && difference > 1) throw FormatError("shape " + std::to_string(i) + " has other triangles than the source");
    }
}

} // namespace

int checkModels(const Disc& disc, const std::string& part, bool pixels) {
    if (!pixels) skipPixels();
    ConvertReport report;
    std::atomic<std::size_t> models{0}, tables{0}, images{0}, sourceBytes{0}, bytes{0}, failures{0};
    std::mutex lock;
    const auto fail = [&](const std::string& path, const std::exception& e) {
        const std::lock_guard hold(lock);
        if (++failures <= 40) std::printf("FAIL %s: %s\n", path.c_str(), e.what());
    };
    eachFile(disc, [&](const SourceFile& f) {
        if (!part.empty() && f.path.find(part) == std::string::npos) return;
        try {
            if (isModel(f.data)) {
                const Model m = readModel(f.data);
                const Bytes b = nativeModel(m, {}, f.path, report);
                checkModel(b, m);
                countVertexWork(b, m, report);
                ++models, sourceBytes += f.data.size, bytes += b.size();
            } else if (isMaterialTable(f.data)) {
                const Model m = readTable(f.data);
                const Bytes b = nativeTable(m, f.path, report);
                checkTable(b);
                ++tables, sourceBytes += f.data.size, bytes += b.size();
            } else if (f.folder == "timg" || f.name.ends_with(".bti")) {
                nativeImage(readImage(f.data, 0, f.name), {});
                ++images;
            }
        } catch (const std::exception& e) { fail(f.path, e); }
    });
    std::printf("models %zu, material tables %zu, images on their own %zu; %.1f MB of models and tables became %.1f MB\n", models.load(), tables.load(), images.load(), double(sourceBytes) / 1048576, double(bytes) / 1048576);
    report.print();
    const ImageTotals t = imageTotals();
    std::printf("different images %zu, %.1f MB became %.1f MB\n%s", t.images, double(t.sourceBytes) / 1048576, double(t.bytes) / 1048576, t.text.c_str());
    std::printf("%s: %zu failures\n", failures ? "FAIL" : "PASS", failures.load());
    return failures ? 1 : 0;
}

// Writes the converted models, tables and images whose path holds `part`: "archive.arc:bdl/name.bdl" becomes
// "archive_name.wmdl".
int exportFiles(const Disc& disc, const std::string& part, const std::string& folder) {
    std::filesystem::create_directories(folder);
    ConvertReport report;
    std::atomic<std::size_t> files{0}, bytes{0}, failures{0};
    eachFile(disc, [&](const SourceFile& f) {
        if (f.path.find(part) == std::string::npos) return;
        std::string name = f.path.substr(f.path.rfind('/', f.path.find(".arc")) + 1);
        for (char& c : name)
            if (c == '/' || c == ':') c = '_';
        try {
            Bytes b;
            if (isModel(f.data)) b = nativeModel(readModel(f.data), {}, f.path, report), name += ".wmdl";
            else if (isMaterialTable(f.data)) b = nativeTable(readTable(f.data), f.path, report), name += ".wtbl";
            else b.assign(f.data.data, f.data.data + f.data.size); // Animations and the like are used as they are
            std::ofstream out(std::filesystem::path(folder) / name, std::ios::binary);
            out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
            if (!out) throw FormatError("cannot write");
            ++files, bytes += b.size();
        } catch (const std::exception& e) {
            ++failures;
            std::fprintf(stderr, "%s: %s\n", f.path.c_str(), e.what());
        }
    });
    std::printf("%zu files, %.1f MB, %zu failures\n", files.load(), double(bytes) / 1048576, failures.load());
    return failures ? 1 : 0;
}

} // namespace ww::convert
