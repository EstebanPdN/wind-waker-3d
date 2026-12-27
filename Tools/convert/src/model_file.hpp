#pragma once
// A model of the disc (BMD2, BMD3, BDL4; J3D) as plain values: joints, matrices, meshes, materials, images.
// The numbers of the source format (attribute, texture coordinate, combiner and blend numbers) are kept as they
// are in the file and end here: nothing of them is written to the port's own files.
#include "bytes.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ww::convert {

struct Vec3 { float x{}, y{}, z{}; };
struct Color8 { std::uint8_t r{}, g{}, b{}, a{}; bool operator==(const Color8&) const = default; };
struct Color16 { std::int16_t r{}, g{}, b{}, a{}; bool operator==(const Color16&) const = default; };

namespace src {
// Vertex attributes, in the file's numbers.
enum Attribute : std::uint32_t { PositionMatrix = 0, TextureMatrix0 = 1, Position = 9, Normal = 10, Color0 = 11, Color1 = 12, Texture0 = 13, Texture7 = 20, NormalTangents = 25, NoAttribute = 255 };
enum IndexKind : std::uint32_t { None = 0, Direct = 1, Index8 = 2, Index16 = 3 };
enum Number : std::uint32_t { U8 = 0, S8 = 1, U16 = 2, S16 = 3, F32 = 4 };
enum ColorNumber : std::uint32_t { RGB565 = 0, RGB8 = 1, RGBX8 = 2, RGBA4 = 3, RGBA6 = 4, RGBA8 = 5 };
enum Image : std::uint8_t { I4 = 0, I8 = 1, IA4 = 2, IA8 = 3, RGB565Image = 4, RGB5A3 = 5, RGBA32 = 6, C4 = 8, C8 = 9, C14X2 = 10, CMPR = 14 };
// Texture coordinate generation.
enum CoordinateType : std::uint8_t { Matrix3x4 = 0, Matrix2x4 = 1, Bump0 = 2, FromColor = 10 };
enum CoordinateSource : std::uint8_t { FromPosition = 0, FromNormal = 1, FromBinormal = 2, FromTangent = 3, FromTexture0 = 4, FromTexCoord0 = 12, FromColor0 = 19, FromColor1 = 20 };
constexpr std::uint8_t IdentityMatrix = 60, TextureMatrixFirst = 30;
enum Primitive : std::uint8_t { Quads = 0x80, Triangles = 0x90, Strip = 0x98, Fan = 0xA0, Lines = 0xA8, LineStrip = 0xB0, Points = 0xB8 };
} // namespace src

struct VertexFormat { std::uint32_t attribute{}, components{}, number{}; std::uint8_t fraction{}; };
struct VertexUse { std::uint32_t attribute{}, kind{}; };

struct Channel {
    std::uint8_t lit{}, materialSource{}, lightMask{}, diffuse{}, attenuation{}, ambientSource{};
    bool operator==(const Channel&) const = default;
};
struct Coordinate { std::uint8_t type{}, source{}, matrix{}; bool operator==(const Coordinate&) const = default; };
struct TextureMatrix {
    std::uint8_t projection{}, info{};
    Vec3 center;
    float scaleS{}, scaleT{};
    std::int16_t rotation{};
    float translationS{}, translationT{};
    std::array<std::array<float, 4>, 4> effect{};
};
struct Order { std::uint8_t coordinate = 0xFF, map = 0xFF, channel = 0xFF; bool operator==(const Order&) const = default; };
struct Stage {
    std::array<std::uint8_t, 4> color{};    // Inputs a, b, c, d
    std::uint8_t colorOp{}, colorBias{}, colorScale{}, colorClamp{}, colorOut{};
    std::array<std::uint8_t, 4> alpha{};
    std::uint8_t alphaOp{}, alphaBias{}, alphaScale{}, alphaClamp{}, alphaOut{};
    bool operator==(const Stage&) const = default;
};
struct Swap { std::uint8_t raster{}, texture{}; bool operator==(const Swap&) const = default; };
struct AlphaTest { std::uint8_t compare0{}, reference0{}, op{}, compare1{}, reference1{}; bool operator==(const AlphaTest&) const = default; };
struct BlendMode { std::uint8_t mode{}, source{}, destination{}, logic{}; bool operator==(const BlendMode&) const = default; };
struct DepthMode { std::uint8_t test{}, compare{}, write{}; bool operator==(const DepthMode&) const = default; };
struct Fog {
    std::uint8_t type{}, adjust{};
    std::uint16_t center{};
    float start{}, end{}, nearZ{}, farZ{};
    Color8 color;
};
struct Indirect {
    bool enabled{};
    std::uint8_t stages{};
    struct Order { std::uint8_t coordinate{}, map{}; bool operator==(const Order&) const = default; };
    std::array<Order, 3> order{};
    struct Matrix { std::array<float, 6> value{}; std::int8_t exponent{}; };
    std::array<Matrix, 3> matrix{};
    struct Scale { std::uint8_t s{}, t{}; bool operator==(const Scale&) const = default; };
    std::array<Scale, 3> scale{};
    struct Use { std::uint8_t stage{}, format{}, bias{}, matrix{}, wrapS{}, wrapT{}, previous{}, lod{}, alpha{}; bool operator==(const Use&) const = default; };
    std::array<Use, 16> use{};
};

struct Material {
    std::string name;
    std::uint16_t source{};     // Index into the file's table of different materials
    std::uint8_t mode{};        // 1 opaque, 2 alpha test, 4 translucent
    std::uint8_t cull{};        // 0 none, 1 front, 2 back, 3 all
    std::uint8_t channelCount{};
    std::array<Channel, 4> channel{};    // Colour 0, alpha 0, colour 1, alpha 1
    std::array<Color8, 2> materialColor{}, ambientColor{};
    std::vector<Coordinate> coordinates;
    std::array<std::optional<TextureMatrix>, 8> matrices{};
    std::array<std::uint16_t, 8> images{};
    std::vector<Order> orders;
    std::vector<Stage> stages;
    std::vector<std::uint8_t> konstColor, konstAlpha;
    std::vector<Swap> swaps;
    std::array<std::array<std::uint8_t, 4>, 4> swapTable{};
    std::array<Color16, 4> registers{};  // 0..2 the registers C0..C2, 3 the start value of the last stage's result
    std::array<Color8, 4> konst{};
    Fog fog;
    AlphaTest alphaTest;
    BlendMode blend;
    DepthMode depth;
    bool depthBeforeTexture{};
    bool dither{};
    Indirect indirect;
};

struct Image {
    std::string name;
    std::uint8_t format{}, alphaKind{};
    std::uint16_t width{}, height{};
    std::uint8_t wrapS{}, wrapT{};
    std::uint8_t paletteFormat{};
    std::uint16_t paletteEntries{};
    std::uint8_t minFilter{}, magFilter{};
    float minLod{}, maxLod{}, lodBias{};
    std::uint8_t levels = 1;
    std::uint8_t edgeLod{}, biasClamp{}, anisotropy{};
    Bytes pixels, palette;      // As in the file
};

struct Primitive { std::uint8_t kind{}; std::uint32_t first{}, count{}; };
struct Corner {                 // One vertex of a primitive: indices into the arrays, direct matrix numbers
    std::array<std::uint16_t, 21> index{};
};
struct Packet {
    std::vector<std::uint16_t> matrices; // Draw matrix numbers; 0xFFFF keeps the one of the packet before
    std::vector<Primitive> primitives;
    std::vector<Corner> corners;
};
struct Shape {
    std::uint8_t matrixKind{};  // 0 one matrix, 1 billboard, 2 billboard around y, 3 several matrices
    float radius{};
    Vec3 low, high;
    std::vector<VertexUse> uses;
    std::vector<Packet> packets;
    bool has(std::uint32_t attribute) const {
        for (const VertexUse& u : uses)
            if (u.attribute == attribute && u.kind != src::None) return true;
        return false;
    }
};
struct Joint {
    std::string name;
    std::uint16_t kind{};
    std::uint8_t noParentScale{};
    Vec3 scale;
    std::array<std::int16_t, 3> rotation{};
    Vec3 translation;
    float radius{};
    Vec3 low, high;
};
struct Node { std::uint16_t type{}, value{}; }; // 0 end, 1 open, 2 close, 0x10 joint, 0x11 material, 0x12 shape
struct Envelope { std::vector<std::uint16_t> joints; std::vector<float> weights; };
struct DrawMatrix { bool weighted{}; std::uint16_t index{}; };

struct Model {
    bool lists{};               // A BDL: the file also has the original's prepared material lists
    std::uint16_t flags{};
    std::vector<Node> nodes;
    std::vector<VertexFormat> formats;
    std::array<View, 13> arrays{}; // Position, normal, tangents, colours 0-1, texture coordinates 0-7
    std::vector<Envelope> envelopes;
    std::vector<std::array<float, 12>> inverseBind;
    std::vector<DrawMatrix> drawMatrices;
    std::vector<Joint> joints;
    std::vector<Shape> shapes;
    std::vector<Material> materials;
    std::vector<Image> images;
    std::vector<Bytes> materialLists; // Of a BDL, one for each material
    const VertexFormat* format(std::uint32_t attribute) const {
        for (const VertexFormat& f : formats)
            if (f.attribute == attribute) return &f;
        return nullptr;
    }
};

bool isModel(View v);
bool isMaterialTable(View v);
Model readModel(View v);        // The views in the result point into v.
Model readTable(View v);        // A material table (BMT): a model that has materials and images only.
Image readImage(View v, std::size_t header, std::string name); // A BTI header inside v; pixels are relative to it.

} // namespace ww::convert
