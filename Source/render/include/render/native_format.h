// The port's own file records: models, looks and images as the PICA200 uses them.
//
// Written once on the Mac by Tools/convert from the owner's disc, read in place on the console. Everything is
// little-endian. An offset counts from the start of the file that holds the record unless said otherwise; 0 means
// "none". Vertices, indices and pixels go to the GPU as they are, so a file with them lives in linear memory at an
// address that is a multiple of 128.
#ifndef WW_RENDER_NATIVE_FORMAT_H
#define WW_RENDER_NATIVE_FORMAT_H

#include <cstddef>
#include <cstdint>

namespace native {

constexpr std::uint32_t kModelMagic = 0x4C444D57;  // "WMDL"
constexpr std::uint32_t kTableMagic = 0x4C42544D;  // "MTBL"
constexpr std::uint16_t kVersion = 3;
constexpr unsigned kGpuAlign = 128;                // Of vertices, indices and pixels inside a file

// ---------------------------------------------------------------------------------------------------------------
// Images
// ---------------------------------------------------------------------------------------------------------------

// The PICA's own texture format numbers (TEXUNITn_TYPE).
enum class PixelFormat : std::uint8_t {
    RGBA8, RGB8, RGBA5551, RGB565, RGBA4, LA8, HILO8, L8, A8, LA4, L4, A4, ETC1, ETC1A4
};
constexpr unsigned bitsPerPixel(PixelFormat f) {
    constexpr std::uint8_t bits[]{32, 24, 16, 16, 16, 16, 16, 8, 8, 8, 4, 4, 4, 8};
    return bits[unsigned(f)];
}

enum ImageFlag : std::uint8_t {
    ImageFrame = 1,        // Not in a file: a copy of the picture (render::copyPicture). `picture` says which one, the
                           // record's own pixels are not used
    ImageWholeS = 2,       // Fills the width in memory though that is not its own width (a repeated image that was
                           // stretched to a power of two)
    ImageWholeT = 4,
    ImageTiles = 8,        // For the game to read, not for the GPU: 8 x 8 texels of the disc's image after each other,
                           // each as 4 x 4 texels in RGBA8 (the mean of four, colours times their alpha) in the PICA's
                           // order. The tiles that small maps are put together from
    ImageNumbers = 16,     // For the game to read: a number for each texel, one byte, the upper row first. The floors
                           // of a dungeon's chart, with the room at each place
    ImageBlended = 32,     // Its smaller levels show something else than the largest one. Only then two levels are
                           // mixed for each pixel, which costs the GPU as much as drawing the pixel twice
};

// One image. As long as the GameCube's image header, and the fields the game's code reads (size, wrap modes, data
// offset) are at the same places with the same meaning. The first row in memory is the bottom one, so that a
// texture coordinate of the disc is used as it is.
struct Image {
    PixelFormat format;
    std::uint8_t alpha;              // 0 opaque, 1 one bit, 2 smooth
    std::uint16_t width, height;     // As on the disc; the game measures with these
    std::uint8_t wrapS, wrapT;       // 0 clamp, 1 repeat, 2 mirror
    std::uint8_t widthLog2, heightLog2; // Size in memory: a power of two, 8 to 1024. A smaller image fills the
                                     // first columns and rows, the rest repeats its edge
    std::uint8_t flags;
    std::uint8_t picture;            // With ImageFrame: a render::Copy
    std::uint32_t dataSize;          // Bytes of all levels
    std::uint32_t reserved1;
    std::uint8_t minFilter, magFilter; // 0 nearest, 1 linear, 2-5 with levels (near/lin, then level near/lin)
    std::uint8_t minLevel, maxLevel; // Level of detail limits, in eighths
    std::uint8_t levels;
    std::uint8_t halved;             // 1: the levels begin with the image at half its size
    std::int16_t levelBias;          // In hundredths of a level
    std::int32_t data;               // Offset of the pixels from this record
};
static_assert(sizeof(Image) == 0x20 && offsetof(Image, width) == 2 && offsetof(Image, wrapS) == 6 && offsetof(Image, data) == 0x1C);

// Where a texel lies in memory, counted in texels: tiles of 8 x 8 whose own order folds the bits of column and row
// together. The row counts from the lowest up, the width is the one in memory.
constexpr unsigned texelIndex(unsigned column, unsigned row, unsigned width) {
    constexpr auto spread = [](unsigned v) { return (v & 1) | (v & 2) << 1 | (v & 4) << 2; };
    return ((row >> 3) * (width >> 3) + (column >> 3)) * 64 + (spread(column & 7) | spread(row & 7) << 1);
}

// ---------------------------------------------------------------------------------------------------------------
// Looks: how a material's colours, images and light are put together, as PICA combiner stages
// ---------------------------------------------------------------------------------------------------------------

// The colours of a material that change while the game runs are bytes of one small table, the parameters. A stage's
// constant colour names four of them.
enum Parameter : std::uint8_t {
    P_Zero = 0,
    P_One = 1,                       // 255
    P_Eighth = 1,                    // P_Eighth + n: n eighths (n 1-7), as 32 * n
    P_Shade = 9,                     // The light in a shadow of the sun, r g b (HD mode); no file has it
    P_Color = 12,                    // The registers C0, C1, C2: 12 bytes, r g b a each; the low 8 bits, as a factor
    P_Konst = 24,                    // The constants K0 to K3: 16 bytes
    P_Fog = 40,                      // Fog colour, and 255
    P_Material = 44,                 // Material colour
    P_Ambient = 48,
    P_Derived = 52,                  // Results of Look::derived
    P_Sum = 64,                      // C0, C1, C2 again, held between 0 and 255, as a summand
    P_Dim = 76,                      // Half the shadow colour, and half the light with its gain (HD mode); no file has them
    P_Bright = 79,
    P_Count = 82
};

// One byte computed from others when a colour changes: clamp((d +- mix(a, b, c)) * scale).
struct Derived {
    std::uint8_t a, b, c, d;         // Parameters
    std::uint8_t subtract;
    std::uint8_t scale;              // 0 x1, 1 x2, 2 x4
    std::uint8_t wrap;               // Keep the low 8 bits instead of the clamp
    std::uint8_t reserved;
};

struct LookStage {
    std::uint32_t source, operand, combiner, scale; // TEXENVn_SOURCE, _OPERAND, _COMBINER, _SCALE
    std::uint8_t constant[4];        // Parameters that make TEXENVn_COLOR: r, g, b, a
};

// What a texture unit shows.
enum UnitImage : std::uint8_t {
    U_Material = 0,                  // + n: the material's image n (0-7)
    U_FogRamp = 0x40,                // The port's own ramp: alpha rises evenly from 0 to 1 along s
    U_None = 0xFF
};

// Where a texture coordinate comes from.
enum class Generator : std::uint8_t {
    None,
    Texture0, Texture1,              // The vertex's coordinates through a matrix of two rows
    Position, Normal,                // Of the vertex as it is in the file, through the matrix of the joint the
                                     // material belongs to and a matrix of two or three rows. As on the disc: one
                                     // joint for the whole shape, whatever moves its vertices
    Light,                           // The red and green of the lit colour: a row of a shading ramp
    Fog,                             // How far the pixel is between fog start and fog end
    Constant,
    Screen                           // For shapes made by hand, on unit 0, divided: where the pixel lies in the
                                     // picture, moved by the vertex's first coordinates (1 is the whole picture)
};

struct LookCoordinate {
    Generator generator;
    std::uint8_t matrix;             // The material's texture matrix, or 0xFF
    std::uint8_t projective;         // Divide by the third row
    std::uint8_t source;             // The coordinate's number in the source material
};

enum LookFlag : std::uint16_t {
    LookLit = 1,                     // Needs the lit colour (channel 0)
    LookLitAlpha = 2,
    LookFogInPrimary = 4,            // The fog amount is in the vertex colour's alpha
    LookAlphaDropped = 8,            // Opaque: the alpha result is not computed
    LookWarp = 16,                   // The source bends a coordinate with another image
    LookApproximate = 32,            // Not exact; listed by the converter
    LookFogless = 64,                // No stage applies fog (no room, or the source has none)
};

// Up to three images, three coordinates and six stages. PRIMARY, the interpolated vertex colour, is
// clamp(mix(low, high, raster[select])) for each component: with it a stage of the source that only mixes two
// constants by the light costs nothing.
struct Look {
    std::uint8_t stageCount;
    std::uint8_t derivedCount;
    std::uint16_t flags;
    std::uint8_t unit[3];            // UnitImage
    std::uint8_t bufferUpdate;       // Bits 0-3 rgb of stages 0-3 go to the buffer, bits 4-7 alpha
    LookCoordinate coordinate[3];    // Of units 0, 1, 2
    std::uint8_t low[4], high[4];    // Parameters
    std::uint8_t select[4];          // 0 red, 1 green, 2 blue, 3 alpha of the lit colour, 4 one
    std::uint8_t bufferColor[4];     // Parameters of the buffer's first value
    LookStage stage[6];
    Derived derived[12];
};
static_assert(sizeof(LookStage) == 20 && sizeof(Look) == 4 + 4 + 12 + 16 + 120 + 96);

// ---------------------------------------------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------------------------------------------

// What becomes of a pixel after its colour is known: the PICA's registers of the same names.
struct PixelState {
    std::uint32_t alphaTest;         // FRAGOP_ALPHA_TEST
    std::uint32_t operation;         // COLOR_OPERATION
    std::uint32_t blend;             // BLEND_FUNC
    std::uint32_t logic;             // LOGIC_OP
    std::uint32_t depth;             // DEPTH_COLOR_MASK: test, function, which colours and whether depth is written
    std::uint32_t cull;              // FACECULLING_CONFIG
    constexpr bool operator==(const PixelState&) const = default;
};
// The words' parts, for the game's code that changes them.
enum class Compare : std::uint32_t { Never, Always, Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
enum class Factor : std::uint32_t { Zero, One, Source, OneMinusSource, Destination, OneMinusDestination, SourceAlpha, OneMinusSourceAlpha, DestinationAlpha, OneMinusDestinationAlpha };
// Seen from the eye, a front face turns clockwise. Both: nothing is drawn; the GPU never sees this one.
enum class Cull : std::uint32_t { None = 0, Back = 1, Front = 2, Both = 3 };
constexpr std::uint32_t kBlending = 0x00E40100;    // COLOR_OPERATION with BLEND_FUNC (else LOGIC_OP)
constexpr std::uint32_t kWriteColor = 0x700, kWriteAlpha = 0x800, kWriteDepth = 0x1000; // In PixelState::depth
constexpr std::uint32_t blendWord(Factor source, Factor destination, Factor alphaSource, Factor alphaDestination) {
    return std::uint32_t(source) << 16 | std::uint32_t(destination) << 20 | std::uint32_t(alphaSource) << 24 |
           std::uint32_t(alphaDestination) << 28; // Both equations 0: add
}
constexpr std::uint32_t blendWord(Factor source, Factor destination) { return blendWord(source, destination, source, destination); }
constexpr std::uint32_t kNoBlend = blendWord(Factor::One, Factor::Zero);
// What opaque things use. The original does not touch the picture's alpha, which is 0 from the start, but for the passes
// that keep a value of their own there. The PICA is faster when it writes all four numbers, so it writes that 0 again.
constexpr std::uint32_t kCover = blendWord(Factor::One, Factor::Zero, Factor::Zero, Factor::Zero);
// Nearer is greater: the depth buffer holds 1 at the near plane and 0 at the far plane.
constexpr std::uint32_t depthWord(Compare compare, std::uint32_t writes) { return 1u | std::uint32_t(compare) << 4 | writes; }
constexpr std::uint32_t alphaWord(Compare compare, unsigned reference) { return compare == Compare::Always ? 0x10u : 1u | std::uint32_t(compare) << 4 | reference << 8; }

struct Fog {                         // The game's fog record
    std::uint8_t type, adjust;
    std::uint16_t center;
    float start, end, nearZ, farZ;
    std::uint8_t color[4];
    std::uint16_t table[10];
};
static_assert(sizeof(Fog) == 0x2C);

struct TextureMatrix {               // The game's texture matrix record
    std::uint8_t projection, info, pad[2];
    float center[3];
    float scaleS, scaleT;
    std::int16_t rotation, pad2;
    float translateS, translateT;
    float effect[4][4];
};
static_assert(sizeof(TextureMatrix) == 0x64);

// How a colour channel is lit.
enum ChannelBit : std::uint16_t {
    ChannelLit = 1, ChannelVertexMaterial = 2, ChannelVertexAmbient = 4,
    ChannelLight0 = 0x100,           // << n: light n shines on it
};

enum DepthBit : std::uint8_t {       // The comparison (Compare), and
    DepthTest = 8, DepthWrite = 16,
};

struct WarpMatrix { float value[2][3]; std::int8_t exponent; std::int8_t pad[3]; };

struct Material {
    std::uint32_t look;              // Offset of the Look
    std::uint32_t shortLook;         // The same without the last stage, the edge light of toon materials; 0: none
    std::uint8_t mode;               // 1 opaque, 2 alpha tested, 4 translucent
    std::uint8_t stageCount;         // Of the source
    std::uint8_t coordinateCount;
    std::uint8_t channelCount;
    std::uint8_t hasFog;
    std::uint8_t hidden;             // Both sides culled
    std::uint8_t depthState;         // DepthBit, and
    std::uint8_t blendState;         // factors (source | destination << 4) that the source keeps also while the
                                     // test or the blending is off: the game switches them on
    std::uint8_t konstSelect[8];     // The game looks for the edge light (K1) in the last stage
    std::uint8_t materialColor[4], ambientColor[4];
    std::uint16_t channel[4];        // ChannelBit of colour 0, alpha 0, colour 1, alpha 1
    std::int16_t color[4][4];        // C0, C1, C2 and the start value of the result
    std::uint8_t konst[4][4];
    std::uint16_t image[8];          // 0xFFFF none
    std::uint32_t matrix[8];         // Offsets of TextureMatrix, 0 none
    PixelState pixel;
    std::uint8_t warpImage, warpCoordinate, warpScaleS, warpScaleT;
    std::uint32_t warpMatrix;        // Offset of up to three WarpMatrix
    Fog fog;
};
static_assert(sizeof(Material) == 8 + 8 + 8 + 8 + 8 + 32 + 16 + 16 + 32 + 24 + 4 + 4 + 0x2C);

// ---------------------------------------------------------------------------------------------------------------
// Meshes
// ---------------------------------------------------------------------------------------------------------------

// A vertex: position (3 floats), then what the shape has of, in this order: normal and matrix number (4 shorts),
// coordinate 0 and coordinate 1 (2 shorts or 2 floats each), colour (4 bytes).
enum ShapeFlag : std::uint16_t {
    ShapeNormal = 1,                 // The normal is there (its place is also there with ShapeSkin alone)
    ShapeSkin = 2,                   // Each vertex names a matrix of its group: 3 * number
    ShapeTexture0 = 4,
    ShapeTexture0Float = 8,
    ShapeTexture1 = 16,
    ShapeTexture1Float = 32,
    ShapeColor = 64,
    ShapeMovement = 128,             // Never in a file: the shorts of the normal's place hold the way the vertex came
                                     // since the last step (shapes made by hand, render.hpp)
};
constexpr unsigned kNormalOne = 16384; // A normal of length 1 in the file's shorts
constexpr unsigned kMovementOne = 32;  // A movement of one unit

struct Shape {
    std::uint8_t matrixKind;         // 0 one matrix, 1 faces the eye, 2 turns about its y axis to the eye, 3 several
    std::uint8_t stride;
    std::uint16_t flags;
    float radius;
    float low[3], high[3];           // The source's box, for the game
    std::uint32_t vertices;          // Offset
    std::uint32_t vertexCount;
    std::uint32_t indices;           // Offset of 16-bit indices, three a triangle
    std::uint32_t indexCount;
    std::uint16_t firstGroup, groupCount;
    float textureStep[2];            // Value of 1 in the shorts of coordinates 0 and 1
    std::uint32_t sources;           // Offset of SourceIndex for each vertex; 0 unless the model can be bent
    float origin[3];                 // Positions count from here: the middle of a shape with one matrix. The PICA's
                                     // numbers have 16 bits, too few for places far from a room's zero
    float extent[3];                 // Half the size of the box around the vertices; 0: several matrices
    std::uint16_t firstCluster, clusterCount;
    std::uint16_t joint;             // The one its material belongs to
    std::uint16_t reserved;
};
static_assert(sizeof(Shape) == 96);

// A run of a shape's triangles that lie together, so that what is outside the view is not sent to the GPU.
// The runs follow each other and make up the whole shape. A shape with one run has none in the file.
struct Cluster {
    std::uint32_t firstIndex, indexCount;
    float center[3], extent[3];      // From the shape's origin
};
constexpr unsigned kClusterTriangles = 96;

struct SourceIndex { std::uint16_t position, normal; }; // In the source's arrays

// Triangles drawn with one set of matrices.
struct Group {
    std::uint32_t firstIndex, indexCount;
    std::uint16_t firstMatrix, matrixCount; // In Model::matrixTable
};
constexpr unsigned kGroupMatrices = 20;

// ---------------------------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------------------------

struct Joint {
    std::uint16_t kind;
    std::uint8_t noParentScale, pad;
    float scale[3];
    std::int16_t rotation[3], pad2;
    float translation[3];
    float radius;
    float low[3], high[3];
};
static_assert(sizeof(Joint) == 64);

struct Model {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint16_t flags;             // The source's load flags (scaling rule)
    std::uint32_t size;
    std::uint32_t packetCount, positionCount, normalCount;
    std::uint16_t jointCount, shapeCount, materialCount, imageCount;
    std::uint16_t drawMatrixCount, rigidMatrixCount, envelopeCount, locked; // locked: a BDL
    std::uint32_t hierarchy;         // u16 kind, u16 number; ends with kind 0
    std::uint32_t joints;
    std::uint32_t jointNames;        // The source's name tables, as on the disc (big-endian)
    std::uint32_t drawMatrixKinds;   // u8 each: 1 weighted
    std::uint32_t drawMatrixNumbers; // u16 each: joint, or envelope
    std::uint32_t envelopeSizes;     // u8 each
    std::uint32_t envelopeJoints;    // u16
    std::uint32_t envelopeWeights;   // float
    std::uint32_t inverseBind;       // 12 floats for each joint
    std::uint32_t shapes, groups;
    std::uint32_t matrixTable;       // Numbers in a pose, which holds a matrix for each joint, then one for each
                                     // envelope
    std::uint32_t clusters;
    std::uint32_t materials;
    std::uint32_t materialIds;       // u16 each: equal numbers are one material used twice
    std::uint32_t materialNames;
    std::uint32_t images;            // Image records, one after the other
    std::uint32_t imageNames;
    std::uint32_t positions, normals; // The source's arrays (3 floats each) when the model can be bent, else 0
    std::uint32_t gpuStart;          // Vertices, indices and pixels from here to the end
};

// A material table: other materials (and images) for a model.
struct Table {
    std::uint32_t magic;
    std::uint16_t version, reserved;
    std::uint32_t size;
    std::uint16_t materialCount, imageCount;
    std::uint32_t materials, materialIds, materialNames, images, imageNames, gpuStart;
};

// The small drawings that the original keeps inside its programs (grass, trees, flags, balls of light), in one file:
// each is a Model with one shape and no material, or an Image with its pixels, under a name.
constexpr std::uint32_t kPartsMagic = 0x54525057;  // "WPRT"
struct Parts {
    std::uint32_t magic;
    std::uint16_t version, count;
    std::uint32_t size, reserved;
};
struct Part {                        // Parts::count of them follow the head
    char name[28];
    std::uint32_t offset;            // From the start of the file, a multiple of kGpuAlign
};
static_assert(sizeof(Part) == 32);

} // namespace native

#endif // WW_RENDER_NATIVE_FORMAT_H
