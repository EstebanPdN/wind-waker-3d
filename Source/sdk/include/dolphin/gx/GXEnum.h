// Names of the numbers found in the game's data and in its own state: image formats, wrap modes, blend factors,
// fog kinds, light curves. Values only.
//
// Rule one of this port (Docs/RENDERER.md): nothing translates GX. This SDK has no GX function, no command stream
// and no register name, so code that still draws the GameCube way does not compile. Drawing is written for the
// PICA200 with Source/render.
#ifndef WW_SDK_GX_ENUM_H
#define WW_SDK_GX_ENUM_H

#include <dolphin/types.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef bool GXBool;
#define GX_FALSE ((GXBool)0)
#define GX_TRUE ((GXBool)1)
#define GX_ENABLE ((GXBool)1)
#define GX_DISABLE ((GXBool)0)

typedef enum { GX_PERSPECTIVE, GX_ORTHOGRAPHIC } GXProjectionType;
typedef enum { GX_NEVER, GX_LESS, GX_EQUAL, GX_LEQUAL, GX_GREATER, GX_NEQUAL, GX_GEQUAL, GX_ALWAYS } GXCompare;
typedef enum { GX_AOP_AND, GX_AOP_OR, GX_AOP_XOR, GX_AOP_XNOR, GX_MAX_ALPHAOP } GXAlphaOp;

// Images on the disc.
typedef enum {
    GX_TF_I4 = 0x0,
    GX_TF_I8 = 0x1,
    GX_TF_IA4 = 0x2,
    GX_TF_IA8 = 0x3,
    GX_TF_RGB565 = 0x4,
    GX_TF_RGB5A3 = 0x5,
    GX_TF_RGBA8 = 0x6,
    GX_TF_CMPR = 0xE
} GXTexFmt;
typedef enum { GX_TF_C4 = 0x8, GX_TF_C8 = 0x9, GX_TF_C14X2 = 0xA } GXCITexFmt;
typedef enum { GX_TL_IA8, GX_TL_RGB565, GX_TL_RGB5A3, GX_MAX_TLUTFMT } GXTlutFmt;
typedef enum { GX_CLAMP, GX_REPEAT, GX_MIRROR, GX_MAX_TEXWRAPMODE } GXTexWrapMode;
typedef enum {
    GX_NEAR,
    GX_LINEAR,
    GX_NEAR_MIP_NEAR,
    GX_LIN_MIP_NEAR,
    GX_NEAR_MIP_LIN,
    GX_LIN_MIP_LIN
} GXTexFilter;
typedef enum { GX_ANISO_1, GX_ANISO_2, GX_ANISO_4, GX_MAX_ANISOTROPY } GXAnisotropy;

// Places in a material.
typedef enum {
    GX_TEXMAP0, GX_TEXMAP1, GX_TEXMAP2, GX_TEXMAP3, GX_TEXMAP4, GX_TEXMAP5, GX_TEXMAP6, GX_TEXMAP7,
    GX_MAX_TEXMAP,
    GX_TEXMAP_NULL = 0xFF
} GXTexMapID;
typedef enum {
    GX_TEXCOORD0, GX_TEXCOORD1, GX_TEXCOORD2, GX_TEXCOORD3, GX_TEXCOORD4, GX_TEXCOORD5, GX_TEXCOORD6, GX_TEXCOORD7,
    GX_MAX_TEXCOORD,
    GX_TEXCOORD_NULL = 0xFF
} GXTexCoordID;
typedef enum { GX_MTX3x4, GX_MTX2x4 } GXTexMtxType;
typedef enum {
    GX_TEXMTX0 = 30, GX_TEXMTX1 = 33, GX_TEXMTX2 = 36, GX_TEXMTX3 = 39, GX_TEXMTX4 = 42,
    GX_TEXMTX5 = 45, GX_TEXMTX6 = 48, GX_TEXMTX7 = 51, GX_TEXMTX8 = 54, GX_TEXMTX9 = 57,
    GX_IDENTITY = 60
} GXTexMtx;
// Constant colour selector of a colour stage: the game looks for K1, the edge light of its toon materials.
typedef enum { GX_TEV_KCSEL_K0 = 0x0C, GX_TEV_KCSEL_K1 = 0x0D, GX_TEV_KCSEL_K2 = 0x0E, GX_TEV_KCSEL_K3 = 0x0F } GXTevKColorSel;

// Pixels.
typedef enum { GX_BM_NONE, GX_BM_BLEND, GX_BM_LOGIC, GX_BM_SUBTRACT, GX_MAX_BLENDMODE } GXBlendMode;
typedef enum {
    GX_BL_ZERO,
    GX_BL_ONE,
    GX_BL_SRC_CLR,
    GX_BL_INV_SRC_CLR,
    GX_BL_SRC_ALPHA,
    GX_BL_INV_SRC_ALPHA,
    GX_BL_DST_ALPHA,
    GX_BL_INV_DST_ALPHA,
    GX_BL_DST_CLR = GX_BL_SRC_CLR,
    GX_BL_INV_DST_CLR = GX_BL_INV_SRC_CLR
} GXBlendFactor;
typedef enum {
    GX_LO_CLEAR, GX_LO_AND, GX_LO_REV_AND, GX_LO_COPY, GX_LO_INV_AND, GX_LO_NOOP, GX_LO_XOR, GX_LO_OR,
    GX_LO_NOR, GX_LO_EQUIV, GX_LO_INV, GX_LO_REV_OR, GX_LO_INV_COPY, GX_LO_INV_OR, GX_LO_NAND, GX_LO_SET
} GXLogicOp;
typedef enum { GX_CULL_NONE, GX_CULL_FRONT, GX_CULL_BACK, GX_CULL_ALL } GXCullMode;

// Light and fog.
typedef enum { GX_DF_NONE, GX_DF_SIGN, GX_DF_CLAMP } GXDiffuseFn;
typedef enum { GX_SRC_REG, GX_SRC_VTX } GXColorSrc;
typedef enum { GX_AF_SPEC, GX_AF_SPOT, GX_AF_NONE } GXAttnFn;
typedef enum { GX_SP_OFF, GX_SP_FLAT, GX_SP_COS, GX_SP_COS2, GX_SP_SHARP, GX_SP_RING1, GX_SP_RING2 } GXSpotFn;
typedef enum { GX_DA_OFF, GX_DA_GENTLE, GX_DA_MEDIUM, GX_DA_STEEP } GXDistAttnFn;
typedef enum {
    GX_FOG_NONE = 0,
    GX_FOG_PERSP_LIN = 2,
    GX_FOG_PERSP_EXP = 4,
    GX_FOG_PERSP_EXP2 = 5,
    GX_FOG_PERSP_REVEXP = 6,
    GX_FOG_PERSP_REVEXP2 = 7,
    GX_FOG_ORTHO_LIN = 10,
    GX_FOG_LIN = GX_FOG_PERSP_LIN
} GXFogType;

#ifdef __cplusplus
}
#endif

#endif // WW_SDK_GX_ENUM_H
