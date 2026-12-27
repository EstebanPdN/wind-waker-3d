// Host regression for the wall traversal broad phase. Edges are inclusive.
#include "port/wall_bounds.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

struct Vec { float x,y,z; };
struct Box {
    Vec lo,hi;
    const Vec* GetMinP() const { return &lo; }
    const Vec* GetMaxP() const { return &hi; }
};
struct Cylinder {
    Vec center;
    float radius,height;
    const Vec* GetCP() const { return &center; }
    float GetR() const { return radius; }
    float GetH() const { return height; }
};

// Original cM3d_Cross_AabCyl, evaluated anew for every sibling.
static bool reference(const Box& b, const Cylinder& c) {
    if (b.lo.x > c.center.x + c.radius) return false;
    if (b.hi.x < c.center.x - c.radius) return false;
    if (b.lo.z > c.center.z + c.radius) return false;
    if (b.hi.z < c.center.z - c.radius) return false;
    if (b.lo.y > c.center.y + c.height) return false;
    if (b.hi.y < c.center.y) return false;
    return true;
}

int main() {
    const Cylinder zero{{0,0,0},0,0};
    assert(port::WallBounds(zero).touches(Box{{0,0,0},{0,0,0}}));
    std::mt19937 rng(17484);
    const auto value = [&] { return float(int(rng()%1600001)-800000)*0.5f; };
    unsigned checks=0, moved=0;
    for (int query=0;query<20000;++query) {
        Cylinder c{{value(),value(),value()},float(rng()%5001)*.125f,float(rng()%8001)*.25f};
        port::WallBounds bounds(c);
        for (unsigned i=0;i<64;++i) {
            const auto p=c.center;
            Box box{{p.x-c.radius,p.y,p.z-c.radius},{p.x+c.radius,p.y+c.height,p.z+c.radius}};
            const auto edge = [&](float v,int sign) {
                return i%3 ? v : std::nextafter(v,sign*INFINITY);
            };
            switch (i%8) {
            case 0: box.lo.x=edge(box.hi.x,1); box.hi.x=box.lo.x+1; break;
            case 1: box.hi.x=edge(box.lo.x,-1); box.lo.x=box.hi.x-1; break;
            case 2: box.lo.z=edge(box.hi.z,1); box.hi.z=box.lo.z+1; break;
            case 3: box.hi.z=edge(box.lo.z,-1); box.lo.z=box.hi.z-1; break;
            case 4: box.lo.y=edge(box.hi.y,1); box.hi.y=box.lo.y+1; break;
            case 5: box.hi.y=edge(box.lo.y,-1); box.lo.y=box.hi.y-1; break;
            default: box.lo={value(),value(),value()}; box.hi={box.lo.x+50,box.lo.y+500,box.lo.z+100};
            }
            const bool hit=reference(box,c);
            assert(bounds.touches(box)==hit);
            ++checks;
            if (hit && rng()%3==0) {
                c.center.x+=float(int(rng()%121)-60);
                c.center.z+=float(int(rng()%121)-60);
                bounds=port::WallBounds(c);
                ++moved;
            }
        }
    }
    std::printf("%u wall boxes, %u corrections\n",checks,moved);
}
