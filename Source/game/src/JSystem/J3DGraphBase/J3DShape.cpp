#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/J3DGraphBase/J3DShape.h"

J3DShape::J3DShape() {
    mFile = NULL;
    mMaterial = NULL;
    mIndex = 0;
    mFlags = 0;
    mRadius = 0.0f;
    mMin.x = mMin.y = mMin.z = 0.0f;
    mMax.x = mMax.y = mMax.z = 0.0f;
}

J3DShape::J3DShape(const native::Model* file, u16 index) {
    mFile = file;
    mMaterial = NULL;
    mIndex = index;
    mFlags = 0;
    const native::Shape& source = getSource();
    mRadius = source.radius;
    mMin.x = source.low[0];
    mMin.y = source.low[1];
    mMin.z = source.low[2];
    mMax.x = source.high[0];
    mMax.y = source.high[1];
    mMax.z = source.high[2];
}
