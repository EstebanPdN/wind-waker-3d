#ifndef JMATH_H
#define JMATH_H

#include "dolphin/mtx/quat.h"
#include "math.h"

bool JMANewSinTable(u8 numBits);
void JMAEulerToQuat(s16 x, s16 y, s16 z, Quaternion* out);
void JMAQuatLerp(Quaternion* a, Quaternion* b, f32 t, Quaternion* out);
f32 JMAHermiteInterpolation(f32 frame, f32 time0, f32 value0, f32 tangent0, f32 time1, f32 value1, f32 tangent1);

inline f32 JMAFastReciprocal(f32 value) {
    return __fres(value);
}

inline f32 JMAFastSqrt(f32 input) {
    return input > 0.0f ? sqrtf(input) : input;
}

namespace JMath {

inline f32 fastReciprocal(f32 value) {
    return JMAFastReciprocal(value);
}

inline void gekko_ps_copy3(void* dst, const void* src) {
    __builtin_memcpy(dst, src, 3 * sizeof(f32));
}

inline void gekko_ps_copy6(void* dst, const void* src) {
    __builtin_memcpy(dst, src, 6 * sizeof(f32));
}

inline void gekko_ps_copy12(void* dst, const void* src) {
    __builtin_memcpy(dst, src, 12 * sizeof(f32));
}

inline void gekko_ps_copy16(void* dst, const void* src) {
    __builtin_memcpy(dst, src, 16 * sizeof(f32));
}

};  // namespace JMath

#endif /* JMATH_H */
