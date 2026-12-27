// Compare the optimized box test with the previous full matrix product.
#include "frustum.hpp"
#include <cassert>
#include <cstdio>
#include <random>

int main() {
    std::mt19937 rng(0x3d5);
    std::uniform_real_distribution<float> v(-2,2);
    render::Frustum f;
    int seen=0, skipped=0;
    for (int mode=0;mode<4;++mode) {
        for (int eye=0;eye<100;++eye) {
            float p[4][4]={{1.33f,0,0,0},{0,1.7f,0,0},{0,0,1.0001f,1},{0,0,-1,0}};
            if (mode==1) p[2][2]=0.001f,p[2][3]=0,p[3][2]=0,p[3][3]=1;
            if (mode==2) p[0][2]=v(rng),p[1][2]=v(rng);
            if (mode==3) for (auto& row:p) for (float& x:row) x=v(rng);
            f.set(p);
            assert(f.axial==(mode!=3));
            for (int shape=0;shape<1000;++shape) {
                float m[3][4],extent[3];
                for (unsigned j=0;j<3;++j) {
                    for (float& x:m[j]) x=v(rng);
                    m[j][3]*=900;
                    extent[j]=std::fabs(v(rng))*150;
                }
                render::Frustum::Planes check,actual;
                bool outside=false;
                for (unsigned i=0;i<6;++i) {
                    float a[4];
                    for (unsigned k=0;k<4;++k)
                        a[k]=i==5 ? -p[2][k] : i%2 ? p[3][k]-p[i/2][k] : p[3][k]+p[i/2][k];
                    auto& q=check[i];
                    for (unsigned k=0;k<4;++k) q[k]=a[0]*m[0][k]+a[1]*m[1][k]+a[2]*m[2][k];
                    q[3]+=a[3];
                    outside |= q[3]+std::fabs(q[0])*extent[0]+std::fabs(q[1])*extent[1]+std::fabs(q[2])*extent[2]<0;
                }
                assert(f.rejects(m,extent,actual)==outside);
                if (outside) { ++skipped; continue; }
                ++seen;
                for (unsigned i=0;i<6;++i)
                    for (unsigned k=0;k<4;++k) assert(check[i][k]==actual[i][k]);
            }
        }
    }
    // Exactly on each face, then one unit of float precision outside it.
    const float unit[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    f.set(unit);
    float m[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,-.5f}};
    const float extent[3]={1,1,.5f};
    render::Frustum::Planes planes;
    for (int i=0;i<3;++i) for (int sign:{-1,1}) {
        float& t=m[i][3];
        const float old=t;
        t=old+2*sign*extent[i];
        assert(!f.rejects(m,extent,planes));
        t=std::nextafter(t,sign*INFINITY);
        assert(f.rejects(m,extent,planes));
        t=old;
    }
    std::printf("Matched %d visible and %d excluded shapes plus all six touching faces.\n",seen,skipped);
}
