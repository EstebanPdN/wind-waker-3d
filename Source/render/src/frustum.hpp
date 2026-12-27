#pragma once
#include <cmath>

namespace render {
// Projection planes are shared by every mesh under the same eye. During the
// box test retain the transformed planes for the mesh's individual clusters.
struct Frustum {
    using Planes = float[6][4];
    Planes eye{};
    bool axial{};

    void set(const float (&p)[4][4]) {
        for (unsigned k=0;k<4;++k) {
            eye[0][k]=p[3][k]+p[0][k];
            eye[1][k]=p[3][k]-p[0][k];
            eye[2][k]=p[3][k]+p[1][k];
            eye[3][k]=p[3][k]-p[1][k];
            eye[4][k]=p[3][k]+p[2][k];
            eye[5][k]=-p[2][k];
        }
        axial = p[3][0]==0 && p[3][1]==0 && p[2][0]==0 && p[2][1]==0 &&
                p[0][1]==0 && p[1][0]==0;
    }

    // The shape is centred on its local origin. Reject on the first
    // separating plane. A visible shape always fills all six rows.
    bool rejects(const float (&m)[3][4], const float* extent, Planes& planes) const {
        for (unsigned i=0;i<6;++i) {
            const float* a=eye[i];
            float* p=planes[i];
            if (axial && i<4) {
                const unsigned axis=i/2;
                for (unsigned k=0;k<4;++k) {
                    // Preserve the product before adding the depth term.
                    const float first=a[axis]*m[axis][k];
                    p[k]=first+a[2]*m[2][k];
                }
            } else if (axial) {
                for (unsigned k=0;k<4;++k) p[k]=a[2]*m[2][k];
            } else {
                for (unsigned k=0;k<4;++k) p[k]=a[0]*m[0][k]+a[1]*m[1][k]+a[2]*m[2][k];
            }
            p[3]+=a[3];
            if (p[3]+std::fabs(p[0])*extent[0]+std::fabs(p[1])*extent[1]+std::fabs(p[2])*extent[2]<0)
                return true;
        }
        return false;
    }
};
} // namespace render
