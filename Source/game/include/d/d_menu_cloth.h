#ifndef D_MENU_CLOTH_H
#define D_MENU_CLOTH_H

#include "SSystem/SComponent/c_sxyz.h"
#include "dolphin/types.h"
#include "SSystem/SComponent/c_xyz.h"
#include "dolphin/gx/GXStruct.h"
#include "m_Do/m_Do_hostIO.h"

class JKRArchive;
struct ResTIMG;

enum {
    MENU_CLOTH_TYPE_DEFAULT = 0,
    MENU_CLOTH_TYPE_FILE_SELECT = 1,
    MENU_CLOTH_TYPE_CLOTH_ONLY = 2,
};
typedef u8 MenuClothType;

class dMCloth_c {
public:
    dMCloth_c();
    virtual ~dMCloth_c();

    void setArchive(JKRArchive* arc) { mpArc = arc; }
    void setClothType(MenuClothType type) { mClothType = type; }

    void cloth_init();
    void init();
    void alpha_out();
    // Sets a camera of its own: the 2D port has to be set again afterwards.
    void draw(const Mtx44 projection);
    void cloth_move_sin();
    void cloth_move_simple();
    void cloth_move();

private:
    static s16 init_angle_z;

public:
    static const int INNER_SIZE = 11;

    /* 0x0008 */ s16 mWaveProgress;
    /* 0x000A */ s16 mFadeInCounter;
    /* 0x000C */ u8 mAlphaOut;
    /* 0x000D */ u8 mCurrentAlpha;
    /* 0x0044 */ JKRArchive* mpArc;
    /* 0x0048 */ cXyz mPosArr[INNER_SIZE * INNER_SIZE];
    cXyz mPosBefore[INNER_SIZE * INNER_SIZE]; // One step ago
    u32 mMoveStep;                            // The step that mPosBefore was kept in
    const ResTIMG* mpImage;
    /* 0x913D */ MenuClothType mClothType;
    /* 0x9140 */ cXyz mScale;
    /* 0x9158 */ csXyz mRot;
    /* 0x915E */ GXColor mClothColor;
    /* 0x9162 */ GXColor mShadowColor;
};

class daCLOTH_ChildHIO_c {
public:
    daCLOTH_ChildHIO_c();
    virtual ~daCLOTH_ChildHIO_c();

public:
    /* 0x0004 */ cXyz scale;
    /* 0x0010 */ cXyz pos;
    /* 0x001c */ csXyz rot;
    /* 0x0022 */ GXColorS10 clothColor;
    /* 0x002a */ GXColorS10 shadowColor;
    /* 0x0032 */ s16 startAlpha;
    /* 0x0034 */ s16 fadeInLength;
    /* 0x0036 */ s16 waveProgressStep;
    /* 0x0038 */ s16 waveFreqX;
    /* 0x003a */ s16 waveFreqY;
    /* 0x003c */ f32 waveAmpX;
    /* 0x0040 */ f32 waveAmpY;
    /* 0x0044 */ f32 waveAmpZ;
    /* 0x0050 */ s16 wavePreSteps;
    /* 0x0054 */ f32 maxStep;
};

class daCLOTH_HIO_c : public JORReflexible {
public:
    daCLOTH_HIO_c();
    virtual ~daCLOTH_HIO_c() {}

    void genMessage(JORMContext* ctx) { UNUSED(ctx); }

public:
    /* 0x0004 */ s8 mNo;
    /* 0x0008 */ daCLOTH_ChildHIO_c mChildren[3];
};

#endif /* D_MENU_CLOTH_H */
