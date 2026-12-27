// c++ -std=c++17 -ISource/port/include Tools/checks/test_cutscene.cpp -o <temporary path>
#include "port/cutscene.hpp"
#include <cassert>
int main() {
    cutscene::Skip s;
    assert(!s.update(true) && s.remaining == 45);
    for (int i = 0; i < 45; ++i) assert(!s.update(false));
    assert(!s.remaining && !s.alpha());
    assert(!s.update(true) && !s.closing);
    assert(!s.update(false));
    assert(!s.update(true) && s.closing);
    for (int i = 0; i < 10; ++i) {
        const int a = s.alpha();
        assert(!s.update(false));
        s.nextFrame();
        assert(s.alpha() > a);
    }
    assert(s.alpha() == 255 && s.update(false));
    s.finish();
    for (int i = 0; i < 10; ++i) s.nextFrame();
    assert(!s.alpha() && !s.remaining);
    s.update(true);
    s.finish();
    assert(!s.update(true) && !s.closing);
    s.update(true);
    for (int i = 0; i < 130; ++i) s.nextFrame();
    assert(!s.alpha() && !s.closing);
}
