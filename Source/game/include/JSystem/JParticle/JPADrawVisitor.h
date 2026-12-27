#ifndef JPADRAWVISITOR_H
#define JPADRAWVISITOR_H

#include "JSystem/JSupport/JSUList.h"
#include "JSystem/JGeometry.h"
#include "dolphin/mtx/mtx.h"
#include "dolphin/types.h"
#include "helpers/endian.h"

class JPABaseEmitter;
class JPABaseParticle;
class JPABaseShape;
class JPAExTexShape;
class JPAExtraShape;
class JPASweepShape;
class JPADraw;
class JPADrawClipBoard;
class JPATextureResource;

class JPADrawContext {
public:
    /* 0x00 */ JPABaseEmitter* pbe;
    /* 0x04 */ JPABaseShape* pbsp;
    /* 0x08 */ JPAExtraShape* pesp;
    /* 0x0C */ JPASweepShape* pssp;
    /* 0x10 */ JPAExTexShape* petx;
    /* 0x14 */ JPADraw* mpDraw;
    /* 0x18 */ JSUList<JPABaseParticle>* mpActiveParticles;
    /* 0x1C */ JPATextureResource* mpTextureResource;
    /* 0x20 */ BE(u16)* pTexIdx;

    static JPADrawClipBoard* pcb;
};

class JPADrawCalcEmitterVisitor {
public:
    virtual ~JPADrawCalcEmitterVisitor() {}
    virtual void calc(const JPADrawContext* pDC) = 0;
};

class JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcParticleVisitor() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2) = 0;
};

class JPADrawCalcScaleX : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleX() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleXBySpeed : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleXBySpeed() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleY : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleY() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleYBySpeed : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleYBySpeed() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleCopyX2Y : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleCopyX2Y() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleAnmTimingNormal : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleAnmTimingNormal() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleAnmTimingRepeatX : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleAnmTimingRepeatX() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleAnmTimingRepeatY : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleAnmTimingRepeatY() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleAnmTimingReverseX : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleAnmTimingReverseX() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcScaleAnmTimingReverseY : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcScaleAnmTimingReverseY() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorPrm : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorPrm() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorEnv : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorEnv() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorCopyFromEmitter : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorCopyFromEmitter() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorAnmFrameNormal : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorAnmFrameNormal() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorAnmFrameRepeat : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorAnmFrameRepeat() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorAnmFrameReverse : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorAnmFrameReverse() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorAnmFrameMerge : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorAnmFrameMerge() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcColorAnmFrameRandom : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcColorAnmFrameRandom() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcAlpha : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcAlpha() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcAlphaFlickNrmSin : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcAlphaFlickNrmSin() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcAlphaFlickAddSin : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcAlphaFlickAddSin() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcAlphaFlickMultSin : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcAlphaFlickMultSin() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcTextureAnmIndexNormal : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcTextureAnmIndexNormal() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcTextureAnmIndexRepeat : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcTextureAnmIndexRepeat() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcTextureAnmIndexReverse : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcTextureAnmIndexReverse() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcTextureAnmIndexMerge : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcTextureAnmIndexMerge() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcTextureAnmIndexRandom : public JPADrawCalcEmitterVisitor, public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcTextureAnmIndexRandom() {}
    virtual void calc(const JPADrawContext* pDC);
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcChildAlphaOut : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcChildAlphaOut() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawCalcChildScaleOut : public JPADrawCalcParticleVisitor {
public:
    virtual ~JPADrawCalcChildScaleOut() {}
    virtual void calc(const JPADrawContext* pDC, JPABaseParticle* param_2);
};

class JPADrawVisitorContainer {
public:
    /* 0x000 */ JPADrawCalcScaleX mCalcScaleX;
    /* 0x004 */ JPADrawCalcScaleXBySpeed mCalcScaleXBySpeed;
    /* 0x008 */ JPADrawCalcScaleY mCalcScaleY;
    /* 0x00C */ JPADrawCalcScaleYBySpeed mCalcScaleYBySpeed;
    /* 0x010 */ JPADrawCalcScaleCopyX2Y mCalcScaleCopyX2Y;
    /* 0x014 */ JPADrawCalcScaleAnmTimingNormal mCalcScaleAnmTimingNormal;
    /* 0x018 */ JPADrawCalcScaleAnmTimingRepeatX mCalcScaleAnmTimingRepeatX;
    /* 0x01C */ JPADrawCalcScaleAnmTimingRepeatY mCalcScaleAnmTimingRepeatY;
    /* 0x020 */ JPADrawCalcScaleAnmTimingReverseX mCalcScaleAnmTimingReverseX;
    /* 0x024 */ JPADrawCalcScaleAnmTimingReverseY mCalcScaleAnmTimingReverseY;
    /* 0x028 */ JPADrawCalcColorPrm mCalcColorPrm;
    /* 0x030 */ JPADrawCalcColorEnv mCalcColorEnv;
    /* 0x038 */ JPADrawCalcColorCopyFromEmitter mCalcColorCopyFromEmitter;
    /* 0x03C */ JPADrawCalcColorAnmFrameNormal mCalcColorAnmFrameNormal;
    /* 0x044 */ JPADrawCalcColorAnmFrameRepeat mCalcColorAnmFrameRepeat;
    /* 0x04C */ JPADrawCalcColorAnmFrameReverse mCalcColorAnmFrameReverse;
    /* 0x054 */ JPADrawCalcColorAnmFrameMerge mCalcColorAnmFrameMerge;
    /* 0x05C */ JPADrawCalcColorAnmFrameRandom mCalcColorAnmFrameRandom;
    /* 0x064 */ JPADrawCalcAlpha mCalcAlpha;
    /* 0x068 */ JPADrawCalcAlphaFlickNrmSin mCalcAlphaFlickNrmSin;
    /* 0x06C */ JPADrawCalcAlphaFlickAddSin mCalcAlphaFlickAddSin;
    /* 0x070 */ JPADrawCalcAlphaFlickMultSin mCalcAlphaFlickMultSin;
    /* 0x074 */ JPADrawCalcTextureAnmIndexNormal mCalcTextureAnmIndexNormal;
    /* 0x07C */ JPADrawCalcTextureAnmIndexRepeat mCalcTextureAnmIndexRepeat;
    /* 0x084 */ JPADrawCalcTextureAnmIndexReverse mCalcTextureAnmIndexReverse;
    /* 0x08C */ JPADrawCalcTextureAnmIndexMerge mCalcTextureAnmIndexMerge;
    /* 0x094 */ JPADrawCalcTextureAnmIndexRandom mCalcTextureAnmIndexRandom;
    /* 0x09C */ JPADrawCalcChildAlphaOut mCalcChildAlphaOut;
    /* 0x0A0 */ JPADrawCalcChildScaleOut mCalcChildScaleOut;
};

#endif /* JPADRAWVISITOR_H */
