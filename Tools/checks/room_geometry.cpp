#include "port/bridge_rotation.hpp"
#include "port/particle_grid.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

namespace {
struct Vec { float x,y,z; };
struct Matrix { float m[3][4]; };

Matrix multiply(const Matrix& a,const Matrix& b) {
    Matrix result;
    for (int i=0;i<3;++i) {
        for (int j=0;j<4;++j)
            result.m[i][j]=a.m[i][0]*b.m[0][j]+a.m[i][1]*b.m[1][j]+a.m[i][2]*b.m[2][j];
        result.m[i][3]+=a.m[i][3];
    }
    return result;
}

void bridge(const Vec& pos, float x, float y, float z) {
    const float sx=std::sin(x),cx=std::cos(x),sy=std::sin(y),cy=std::cos(y),sz=std::sin(z),cz=std::cos(z);
    const Matrix origin={{{1,0,0,pos.x},{0,1,0,pos.y},{0,0,1,pos.z}}};
    const Matrix pitch={{{1,0,0,0},{0,cx,-sx,0},{0,sx,cx,0}}};
    const Matrix yaw={{{cy,0,sy,0},{0,1,0,0},{-sy,0,cy,0}}};
    const Matrix roll={{{cz,-sz,0,0},{sz,cz,0,0},{0,0,1,0}}};
    const auto hinge=multiply(yaw,pitch);
    Vec step;
    port::bridge::segment(step,sy,cy,sx,cx,75);
    assert(step.x==hinge.m[0][2]*75 && step.y==hinge.m[1][2]*75 && step.z==hinge.m[2][2]*75);
    const auto before=multiply(multiply(multiply(origin,yaw),pitch),roll);
    Matrix now;
    port::bridge::plank(now.m,pos,sy,cy,sx,cx,sz,cz);
    for (unsigned i=0;i<3;++i)
        for (unsigned j=0;j<4;++j) assert(before.m[i][j]==now.m[i][j]);
}
}

int main() {
    std::mt19937 random(0x8500);
    std::uniform_real_distribution<float> value(-2,2);
    constexpr float angle=3.14159265358979323846f/32768;
    for (int i=0;i<262144;++i) {
        const Vec pos={value(random)*100000,value(random)*3000,value(random)*100000};
        bridge(pos,short(i)*angle,short(random())*angle,i%4 ? short(random())*angle : 0);
    }
    unsigned points=0;
    for (int r=1;r<=8;++r) for (int c=1;c<=8;++c) {
        for (int frame=0;frame<128;++frame) {
            float corner[4][2];
            for (auto& vertex:corner) for (auto& f:vertex) f=value(random);
            for (int i=0;i<=r;++i) for (int j=0;j<=c;++j) {
                const float v=float(i)/r,u=float(j)/c;
                const float weights[4]={(1-u)*(1-v),u*(1-v),u*v,(1-u)*v};
                port::ParticleGridPoint p;
                p.set(u,v,corner);
                float s=0,t=0;
                for (int k=0;k<4;++k) {
                    assert(p.weight[k]==weights[k]);
                    s+=weights[k]*corner[k][0];
                    t+=weights[k]*corner[k][1];
                }
                assert(s==p.s && t==p.t);
                ++points;
            }
        }
    }
    std::printf("262144 bridge transforms and %u particle coordinates match.\n",points);
}
