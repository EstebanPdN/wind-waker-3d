#ifndef J3DTEVS_H
#define J3DTEVS_H

#include "JSystem/J3DGraphBase/J3DStruct.h"

extern const J3DLightInfo j3dDefaultLightInfo;
extern const J3DTexMtxInfo j3dDefaultTexMtxInfo;
extern const J3DIndTexMtxInfo j3dDefaultIndTexMtxInfo;
extern const J3DFogInfo j3dDefaultFogInfo;

class J3DLightObj {
public:
    J3DLightObj() : mInfo(j3dDefaultLightInfo) {}

    J3DLightInfo& getLightInfo() { return mInfo; }

    J3DLightInfo mInfo;
};

#endif /* J3DTEVS_H */
