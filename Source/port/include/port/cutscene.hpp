#pragma once

// Game thread only. No pointers to actors or to scene files survive a step.
namespace cutscene {
struct Skip {
    static constexpr int window = 45, fade = 10;
    int remaining = 0, level = 0, budget = 0;
    bool closing = false;

    void finish() {
        remaining = budget = 0;
        closing = false;
    }
    bool update(bool startEdge) {
        if (!closing && !level && startEdge) {
            if (remaining) {
                closing = true;
                budget = 120;
                remaining = 0;
            } else remaining = window;
        } else if (remaining) --remaining;
        return closing && level == fade;
    }
    void nextFrame() {
        if (closing && --budget <= 0) finish();
        if (closing && level < fade) ++level;
        if (!closing && level) --level;
    }
    unsigned char alpha() const { return level * 255 / fade; }
};
inline Skip skip;
}
