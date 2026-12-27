// The search for the two keys around a frame in J3DAnimation.cpp compares whole numbers; the game's compared floats.
// Both over random tables: the same answer, bit by bit.
// python3 -c "t=open('Source/game/src/JSystem/J3DGraphAnimator/J3DAnimation.cpp').read(); h=t.index('f32 J3DHermiteInterpolationS('); a=t.index('template <int Size>'); open('/tmp/keys.inc','w').write(t[h:t.index('#else',h)]+t[a:t.index('template <typename T>',a)])" && c++ -std=c++20 -O2 -ffp-contract=off -I/tmp Tools/checks/keys.cpp -o /tmp/keys && /tmp/keys
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
typedef float f32;
typedef std::int16_t s16;
typedef std::uint16_t u16;
template <class T> struct Big {              // As in the game's files
    std::uint8_t b[2];
    operator T() const { return T(b[0] << 8 | b[1]); }
    void operator=(int v) { b[0] = std::uint8_t(v >> 8), b[1] = std::uint8_t(v); }
};
#define BE(T) Big<T>
struct J3DAnmKeyTableBase { BE(u16) mMaxFrame, mOffset, mType; };
#include "keys.inc"

static f32 original(f32 frame, J3DAnmKeyTableBase* table, BE(s16)* data) {
    const int size = table->mType == 0 ? 3 : 4;
    if (frame < data[0]) return data[1];
    if (data[size * (table->mMaxFrame - 1)] <= frame) return data[size * (table->mMaxFrame - 1) + 1];
    int num = table->mMaxFrame;
    while (num > 1) {
        const int mid = num / 2;
        if (frame >= data[size * mid]) data += size * mid, num -= mid;
        else num = mid;
    }
    return J3DHermiteInterpolationS(frame, &data[0], &data[1], &data[size - 1], &data[size], &data[size + 1], &data[size + 2]);
}

int main() {
    std::mt19937 random(1);
    unsigned long seen = 0, wrong = 0;
    for (int round = 0; round < 200000; ++round) {
        static BE(s16) data[4 * 80];
        J3DAnmKeyTableBase table;
        const int size = 3 + random() % 2, count = 2 + random() % 70;
        table.mType = size - 3, table.mMaxFrame = count, table.mOffset = 0;
        int time = int(random() % 20) - 10;
        for (int k = 0; k < count; ++k) {
            data[size * k] = time, time += random() % 12; // Two at the same time happen, too
            for (int i = 1; i < size; ++i) data[size * k + i] = random() % 4 ? int(random() % 65536) - 32768 : 0;
        }
        for (int i = 0; i < 40; ++i, ++seen) {
            const f32 frame = random() % 3 ? std::uniform_real_distribution<f32>(-20, f32(time + 10))(random) : f32(int(random() % 200) - 20);
            const f32 a = original(frame, &table, data), b = J3DGetKeyFrameInterpolationS(frame, &table, data);
            wrong += std::memcmp(&a, &b, 4) != 0;
        }
    }
    std::printf("%lu frames, %lu wrong\n", seen, wrong);
    return wrong != 0;
}
