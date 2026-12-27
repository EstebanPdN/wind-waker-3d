// The photos of the picto box: 152 x 104 pixels from the middle of the picture. The save keeps them in the GameCube's
// own compressed format, so that a photo is the same data here and there; the screen shows them as a Print.
#ifndef WW_PORT_PHOTO_HPP
#define WW_PORT_PHOTO_HPP

#include "render/native_format.h"

#include <cstdint>

namespace photo {

constexpr unsigned kWidth = 152, kHeight = 104;
constexpr unsigned kStoredBytes = kWidth * kHeight / 2;
constexpr unsigned kPictureBytes = 400 * 240 * 2;   // Of render::readPicture()

// One pixel of the photo in the whole picture, as red, green and blue of 5, 6 and 5 bits. The camera's frame shows the
// same part of the world in both shapes of the picture: pixel for pixel what the GameCube's copy kept.
inline std::uint16_t pixel(const std::uint16_t* picture, unsigned x, unsigned y) {
    return picture[(200 - kWidth / 2 + x) * 240 + 239 - (90 - kHeight / 2 + y)];
}
// Its brightness as a television counts it: 16 black, 235 white.
std::uint8_t brightness(std::uint16_t pixel);

// A photo as an image for the screen; in linear memory, at a multiple of 128. The GPU must not be reading it while it
// changes: render::finish() comes first.
struct alignas(native::kGpuAlign) Print {
    native::Image image;
    alignas(native::kGpuAlign) std::uint16_t pixels[256 * 128];

    void take(const std::uint16_t* picture, bool grey);
    void show(const std::uint8_t* stored);
    bool shows(const std::uint8_t* stored) const; // Whether show() would change nothing
private:
    std::uint32_t mark_;             // Of the stored photo it shows
    void put(unsigned x, unsigned y, std::uint16_t pixel);
    void finish();
};

} // namespace photo

#endif // WW_PORT_PHOTO_HPP
