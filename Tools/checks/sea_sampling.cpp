// Offline equivalence check for the sea grid and the sea-chart redraw predicate.
#include "port/sea_sampling.hpp"
#include "port/touch.hpp"
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

namespace {
constexpr int N = 65;
constexpr float outside = -42.0f;
float table[N*N];

float reference(float x, float z, float minX, float minZ) {
    const float cx = (x-minX)*(1.0f/800), cz = (z-minZ)*(1.0f/800);
    if (!(cx>=0 && cz>=0 && cx<64 && cz<64)) return outside;
    const int column = int(cx), row = int(cz);
    const float px = cx-column, pz = cz-row;
    const float* h = table+column+row*N;
    const float side = px>=pz ? h[1] : h[N];
    const float more = px>=pz ? px : pz, less = px>=pz ? pz : px;
    return h[0]+more*(side-h[0])+less*(h[N+1]-side);
}

void chart() {
    static touch::State a{}, b{};
    a.playing = a.sea = true;
    a.charts = 49;
    b = a;
    assert(touch::sameSea(a,b));
    b.bombs = b.arrows = 1;
    assert(touch::sameSea(a,b));
    for (auto field : {&touch::State::room, &touch::State::floor, &touch::State::chartX,
                       &touch::State::chartY, &touch::State::forwardX, &touch::State::forwardY,
                       &touch::State::wind, &touch::State::recovered, &touch::State::charts}) {
        b = a;
        --(b.*field);
        assert(!touch::sameSea(a,b) && !touch::sameSea(b,a));
    }
    for (int i=0; i<49; ++i) {
        b = a;
        b.known[i] = true;
        assert(!touch::sameSea(a,b));
        b = a;
        b.treasure[i].open = true;
        assert(!touch::sameSea(a,b));
    }
    b=a; b.playing=false;
    assert(!touch::sameSea(a,b));
    b=a; b.sea=false;
    assert(!touch::sameSea(a,b));
}

void physics() {
    struct Vec { float x,y,z; };
    port::sea::Planes<Vec> surface;
    int misses=0;
    for (int frame=0;frame<8;++frame) {
        surface.clear();
        for (unsigned x=0;x<64;++x) for (unsigned z=0;z<64;++z) {
            for (bool high : {false,true}) {
                const Vec n={float(x+1),high ? 7.f : 11.f,float(z+2)};
                const float base=frame*7081.f+x+67*z;
                for (int k=0;k<8;++k) {
                    const float px=800.f*x+k+32, pz=800.f*z+k*5;
                    const float y=surface.sample(x,z,high,px,pz,[&](Vec* normal,float* b){
                        *normal=n;
                        *b=base;
                        ++misses;
                    });
                    const float expected=-(n.x*px+n.z*pz+base)/n.y;
                    assert(std::bit_cast<unsigned>(y)==std::bit_cast<unsigned>(expected));
                }
            }
        }
        // Rebuilding a table at the same origin must discard the very
        // last plane even if room, cell and side are unchanged.
        surface.clear();
        assert(surface.sample(63,63,true,5,5,[](Vec* n,float* b){
            *n={0,1,0};
            *b=-7;
        })==7);
    }
    assert(misses==8*64*64*2);
}
}

int main() {
    std::mt19937 rng(0x5741);
    std::uniform_real_distribution<float> value(-900.f,900.f), origin(-350000.f,350000.f);
    int checks = 0;
    auto verify = [&](float x, float z, float minX, float minZ) {
        const auto col = port::sea::axis<N,800>(x,minX);
        const auto row = port::sea::axis<N,800>(z,minZ);
        const auto result = port::sea::height<N>(table,col,row,outside);
        const auto expected = reference(x,z,minX,minZ);
        assert(std::bit_cast<unsigned>(result)==std::bit_cast<unsigned>(expected));
        ++checks;
    };
    for (int frame=0; frame<128; ++frame) {
        for (float& h : table) h=value(rng);
        const float startX=origin(rng), startZ=origin(rng);
        for (int ring=0; ring<5; ++ring)
            for (int z=-16; z<=16; ++z)
                for (int x=-16; x<=16; ++x) {
                    const float wx=(int(startX/125)+x*(1<<ring))*125.f;
                    const float wz=(int(startZ/125)+z*(1<<ring))*125.f;
                    verify(wx,wz,startX-25600,startZ-25600);
                    verify(wx,wz,startX-25600+value(rng),startZ-25600+value(rng));
                }
        for (int i=0; i<N; ++i) {
            const float v=i*800.f;
            for (float x : {std::nextafter(v,-INFINITY), v, std::nextafter(v,INFINITY), v+400})
                for (float z : {x,0.f,51199.f,51200.f}) verify(x,z,0,0);
        }
    }
    chart();
    physics();
    std::printf("%d sea samples match bit for bit. Chart checks passed.\n",checks);
}
