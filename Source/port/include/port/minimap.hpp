#pragma once

// Game thread only. The panel thread receives the finished copy in its View.
namespace minimap {
constexpr unsigned short seaWash = 1;  // Tinted paper. Zero is bare paper.
// The HD frame's inside edges are x=142..282, y=51..211. A single
// square projection leaves space for the trim and keeps both zooms aligned.
constexpr int side = 128;
constexpr int left = 213 - side / 2, top = 132 - side / 2;
constexpr bool contains(int x, int y) {
    return unsigned(x - left) < side && unsigned(y - top) < side;
}
static_assert(side % 8 == 0 && left >= 145 && left + side <= 280 && top >= 54 && top + side <= 209);

// Offshore, the GameCube camera can scroll the entire island out of the
// minimap. Keep the chart and boat together, with room for the heading arrow.
// Coordinates are in the original square chart, before camera scrolling.
struct CoastView {
    int x, y, size;
    constexpr float project(float coord, int offset) const {
        return offset + coord * (float(size) / side);
    }
    static constexpr CoastView fit(float boatX, float boatY) {
        constexpr int pad = 14;
        const auto extent = [](float p) { return p > side/2 ? p : side-p; };
        const float width = extent(boatX), height = extent(boatY);
        const float span = width > height ? width : height;
        if (span <= side-pad) return {0,0,side};
        const int n = int(side*(side-pad)/span);
        const int size = n > 0 ? n : 1;
        const auto origin = [size](float p) {
            const int start = int(side/2 - p*(float(size)/side) + .5f);
            return start < 0 ? 0 : start > side-size ? side-size : start;
        };
        return {origin(boatX), origin(boatY), size};
    }
};
struct Frame {
    bool valid, zoom, coast;
    short from, to;                    // The rows that roomPlan() wrote last: all others are as they were
    unsigned short pixels[side * side]; // RGB565, top row first
};
void enable(bool on);
// True only if the previous frame's pixels were reused without a write.
bool read(Frame& out);
bool roomPlan(Frame& out, bool zoom); // Sets from and to. Optional fallback for rooms without an authored map
} // namespace minimap
