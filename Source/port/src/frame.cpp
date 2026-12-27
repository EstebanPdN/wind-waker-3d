#include "port/frame.hpp"

#include "port/host.hpp"
#include "port/picture.hpp"
#include "render/render.hpp"

namespace frame {
namespace {

constexpr std::uint32_t kClock = 40500000;          // Ticks of the GameCube's clock in a second
unsigned gLength = 2;                               // Of the step, in pictures of the screen
unsigned gNext;                                     // The refresh of the screen at which the next step starts
bool gRunning;
bool gPrimed;
float gBlocked;

unsigned lengthOf(std::uint32_t ticks, unsigned pictures) {
    if (ticks) return ticks > kClock / 45 ? 2 : 1;
    return pictures > 1 ? 2 : 1;
}

} // namespace

void begin(std::uint32_t ticks, unsigned pictures, std::uint32_t backColor) {
    gLength = lengthOf(ticks, pictures);
    const double before = os::milliseconds();
    render::beginStep(gLength);
    if (render::stopped()) os::stop("the GPU stopped");
    gBlocked = float(os::milliseconds() - before);
    render::clearColor(backColor);
}
float blocked() { return gBlocked; }

void end() {
    picture::border();
    render::endStep();
}

unsigned length() { return gLength; }

// A step that took too long is made up for by the ones after it: the pictures already waiting hide it, and the game
// keeps its speed. Only a long stop (loading) counts as time that did not pass.
void wait() {
    const unsigned now = render::refreshes();
    if (!gRunning) {
        gRunning = true;
        gNext = now;
    }
    gNext += gLength;
    if (int(now - gNext) > 4) {
        gNext = now;
        gPrimed = false;
    }
    // A two-picture step is handed over as a pair. Build one refresh of
    // headroom when play begins so the first picture can span a second
    // refresh without starving the LCD. Keep the same two-refresh period
    // thereafter, including across intervening menus.
    if (!gPrimed && gLength == 2 && int(gNext - now) > 0) {
        --gNext;
        gPrimed = true;
    }
    render::waitRefresh(gNext);
}

void wait(std::uint32_t ticks, unsigned pictures) {
    render::waitRefresh(render::refreshes() + lengthOf(ticks, pictures));
}

} // namespace frame
