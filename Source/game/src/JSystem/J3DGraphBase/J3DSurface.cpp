#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphBase/J3DSurface.h"
#include "JSystem/J3DGraphBase/J3DMaterial.h"
#include "JSystem/J3DGraphBase/J3DSys.h"
#include "string.h"

#include <new>

u16 J3DSurface::partsOf(u32 diffFlag) {
    static const struct {
        u32 flags;
        u16 part;
    } table[] = {
        {0x00000001, PART_MAT_COLOR},
        {0x000000F2, PART_LIGHT},
        {0x00000F00, PART_TEX_MTX},
        {0x000F0000, PART_IMAGE},
        {0x00F00000, PART_LOOK},
        {0x01000000, PART_COLOR},
        {0x02000000, PART_STAGE_NUM},
        {0x10000000, PART_FOG},
        {0x20000000, PART_BLEND},
    };
    u16 parts = 0;
    for (u32 i = 0; i < ARRAY_SIZE(table); i++)
        if (diffFlag & table[i].flags) parts |= table[i].part;
    return parts;
}

static u32 sTaken;

static bool usesMatrix(native::Generator generator) {
    return generator == native::Generator::Texture0 || generator == native::Generator::Texture1 ||
           generator == native::Generator::Position || generator == native::Generator::Normal;
}

void J3DSurface::take(J3DMaterial& material, const J3DTexture* images, const J3DSurface* base) {
    const J3DTevBlock& tev = *material.getTevBlock();
    J3DColorBlock& color = *material.getColorBlock();
    const J3DPEBlock& pixel = *material.getPEBlock();

    if (mParts & PART_LOOK) {
        mLook = tev.mLook;
        mShortLook = tev.mShortLook;
        mFullStageNum = tev.mSource->stageCount;
    }
    if (mParts & PART_STAGE_NUM) mStageNum = tev.mTevStageNum;
    if (mParts & PART_COLOR) {
        for (int i = 0; i < 3; i++) {
            const GXColorS10& c = tev.mTevColor[i].mColor;
            mColors.color[i][0] = c.r;
            mColors.color[i][1] = c.g;
            mColors.color[i][2] = c.b;
            mColors.color[i][3] = c.a;
        }
        memcpy(mColors.konst, tev.mTevKColor, sizeof(mColors.konst));
    }
    if (mParts & PART_MAT_COLOR) memcpy(mColors.material, &color.mMatColor[0].mColor, 4);
    if (mParts & PART_AMB_COLOR) memcpy(mColors.ambient, &color.mAmbColor[0].mColor, 4);
    if (mParts & PART_LIGHT) {
        mChannel[0] = color.mColorChan[0].mBits;
        mChannel[1] = color.mColorChan[1].mBits;
        const J3DLightObj* light = color.mLight[0];
        mHasLight = light != NULL;
        if (light != NULL) {
            mLight.place[0] = light->mInfo.mLightPosition.x;
            mLight.place[1] = light->mInfo.mLightPosition.y;
            mLight.place[2] = light->mInfo.mLightPosition.z;
            mLight.color[0] = light->mInfo.mColor.r / 255.0f;
            mLight.color[1] = light->mInfo.mColor.g / 255.0f;
            mLight.color[2] = light->mInfo.mColor.b / 255.0f;
            mLight.color[3] = light->mInfo.mColor.a / 255.0f;
        }
    }
    if (mParts & PART_TEX_MTX) {
        // The look with all stages has every coordinate that the shorter one has.
        const native::Look* look = mParts & PART_LOOK ? mLook : base->mLook;
        J3DTexGenBlock& gen = *material.getTexGenBlock();
        mWorldTexMtx = 0;
        for (int i = 0; i < 3; i++) {
            mSource[i] = 0xFF;
            const native::LookCoordinate& c = look->coordinate[i];
            if (!usesMatrix(c.generator) || c.source >= 8) continue;
            J3DTexMtx* m = gen.getTexMtx(gen.mTexCoord[c.source].getTexMtxNo());
            if (m == NULL) continue;
            mSource[i] = c.source;
            memcpy(&mTexMtx[i], m->getMtx(), sizeof(Mtx));
            if (m->isWorld()) mWorldTexMtx |= 1 << i;
        }
    }
    if (mParts & PART_FOG) {
        const J3DFogInfo& fog = pixel.mFog;
        const bool there = pixel.mHasFog && fog.mType != 0;
        mFogStart = there ? fog.mStartZ : 0.0f;
        mFogEnd = there ? fog.mEndZ : 0.0f;
        mFogRound = there && fog.mAdjEnable != 0;
        memcpy(mColors.fog, &fog.mColor, 4);
    }
    if (mParts & PART_BLEND) {
        mPixel.operation = native::kBlending;
        mPixel.logic = 0;
        mPixel.blend = pixel.mBlend.word();
        mPixel.depth = pixel.mZMode.word() | native::kWriteColor | (pixel.mBlend.isMix() ? 0 : native::kWriteAlpha);
    }
    if (mParts & PART_PIXEL) {
        mPixel.alphaTest = pixel.mAlphaComp.mWord;
        mPixel.cull = u32(color.mCullMode);
    }
    if (mParts & PART_IMAGE) takeImages(material, images);
    mKept = NULL;
    mTaken = ++sTaken;
}

void J3DSurface::takeImages(J3DMaterial& material, const J3DTexture* images) {
    for (u32 i = 0; i < 8; i++) mImage[i] = images->find(material.getTexNo(i));
    mKept = NULL;
    if (mTaken != 0) mTaken = ++sTaken;
}

const render::Surface* J3DSurface::keep(const J3DSurface& base, const J3DSurface* own) {
    if (base.mTaken == 0) return NULL;
    const J3DSurface& top = own != NULL && own->mTaken != 0 ? *own : base;
    const u32 step = render::step();
    const u32 light = j3dSys.getSceneLightStamp();
    const u8 writes = j3dSys.getWrites();
    if (top.mKept == NULL || top.mKeptStep != step || top.mKeptBase != base.mTaken || top.mKeptLight != light || top.mKeptWrites != writes) {
        top.mKept = top.make(base);
        top.mKeptStep = step;
        top.mKeptBase = base.mTaken;
        top.mKeptLight = light;
        top.mKeptWrites = writes;
    }
    return top.mKept;
}

const render::Surface* J3DSurface::make(const J3DSurface& base) const {
    const J3DSurface& pixel = having(PART_PIXEL, base);
    if (pixel.mPixel.cull == u32(native::Cull::Both)) return NULL;

    const J3DSurface& looks = having(PART_LOOK, base);
    const native::Look* look = looks.mLook;
    if (having(PART_STAGE_NUM, base).mStageNum < looks.mFullStageNum && looks.mShortLook != NULL) look = looks.mShortLook;

    // Only what this look uses is kept.
    const J3DSurface& matrices = having(PART_TEX_MTX, base);
    u8 from[3];
    u32 matrixNum = 0;
    for (int i = 0; i < 3; i++) {
        from[i] = 0xFF;
        const native::LookCoordinate& c = look->coordinate[i];
        if (!usesMatrix(c.generator)) continue;
        for (int j = 0; j < 3; j++) {
            if (matrices.mSource[j] == c.source) {
                from[i] = j;
                matrixNum++;
                break;
            }
        }
    }
    const J3DSurface& light = having(PART_LIGHT, base);
    const bool lit = ((light.mChannel[0] | light.mChannel[1]) & native::ChannelLit) != 0;
    const bool ownLight = lit && light.mHasLight;

    u8* memory = (u8*)render::keepBytes(sizeof(render::Surface) + matrixNum * sizeof(render::Matrix) + (ownLight ? sizeof(render::Light) : 0));
    if (memory == NULL) return NULL;
    render::Surface& s = *new (memory) render::Surface{}; // The memory holds what an earlier step left there
    memory += sizeof(render::Surface);

    s.look = look;
    const J3DSurface& images = having(PART_IMAGE, base);
    s.worldTextures = 0;
    for (int i = 0; i < 3; i++) {
        s.image[i] = look->unit[i] < 8 ? images.mImage[look->unit[i]] : NULL;
        s.texture[i] = NULL;
        if (from[i] != 0xFF) {
            render::Matrix* m = (render::Matrix*)memory;
            memory += sizeof(render::Matrix);
            *m = matrices.mTexMtx[from[i]];
            s.texture[i] = m;
            if (matrices.mWorldTexMtx >> from[i] & 1) s.worldTextures |= 1 << i;
        }
    }
    s.light[0] = s.light[1] = NULL;
    if (ownLight) {
        render::Light* l = (render::Light*)memory;
        *l = light.mLight;
        s.light[0] = l;
    } else if (lit) {
        s.light[0] = j3dSys.keepSceneLight(0);
    }
    if (lit) s.light[1] = j3dSys.keepSceneLight(1);
    s.channel[0] = light.mChannel[0];
    s.channel[1] = light.mChannel[1];

    s.colors = having(PART_COLOR, base).mColors;
    memcpy(s.colors.material, having(PART_MAT_COLOR, base).mColors.material, 4);
    memcpy(s.colors.ambient, having(PART_AMB_COLOR, base).mColors.ambient, 4);
    const J3DSurface& fog = having(PART_FOG, base);
    memcpy(s.colors.fog, fog.mColors.fog, 4);
    s.fogStart = fog.mFogStart;
    s.fogEnd = fog.mFogEnd;
    s.fogRound = fog.mFogRound;
    s.marks = render::Marks::None;
    s.mark = 0;

    s.pixel = having(PART_BLEND, base).mPixel;
    s.pixel.alphaTest = pixel.mPixel.alphaTest;
    s.pixel.cull = pixel.mPixel.cull;
    const J3DSys::Writes writes = j3dSys.getWrites();
    s.overMask = writes == J3DSys::WRITES_OVER_MASK;
    if (writes == J3DSys::WRITES_COLOR || s.overMask) s.pixel.depth &= ~native::kWriteAlpha;
    if (writes == J3DSys::WRITES_LIGHT) s.pixel.depth = (s.pixel.depth & ~native::kWriteColor) | native::kWriteAlpha;
    if (s.overMask) {                // What asks the mask: the eyes
        const u32 target = s.pixel.blend >> 20 & 15;
        if (target == u32(native::Factor::DestinationAlpha) || target == u32(native::Factor::OneMinusDestinationAlpha)) s.marks = render::Marks::Where;
    }
    if (writes == J3DSys::WRITES_UNMASK) s.marks = render::Marks::Clear;
    if (writes == J3DSys::WRITES_ALPHA || writes == J3DSys::WRITES_UNMASK) {
        s.pixel.depth = (s.pixel.depth & ~native::kWriteColor) | native::kWriteAlpha;
        if (s.pixel.blend == native::kCover) s.pixel.blend = native::kNoBlend;
    }
    return &s;
}
