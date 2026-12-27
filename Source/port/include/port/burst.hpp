// A hardware test can sample three LCD pictures without pausing the game loop.
#pragma once
#include <cstdint>

namespace render {
bool captureNumbered(std::uint8_t* pixels, unsigned& shown);
}
namespace os {
bool beginBurst(const char* name);
bool finishBurst();
}
