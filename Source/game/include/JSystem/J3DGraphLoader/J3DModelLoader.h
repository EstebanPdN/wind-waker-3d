#ifndef J3DMODELLOADER_H
#define J3DMODELLOADER_H

#include "JSystem/J3DGraphAnimator/J3DModelData.h"

// Models and material tables as the converter wrote them (render/native_format.h). Null for anything else.
class J3DModelLoaderDataBase {
public:
    static J3DModelData* load(const void* file, u32 flags);
    static J3DModelData* loadBinaryDisplayList(const void* file, u32 flags); // The source's locked models (BDL)
    static J3DMaterialTable* loadMaterialTable(const void* file);
};

#endif /* J3DMODELLOADER_H */
