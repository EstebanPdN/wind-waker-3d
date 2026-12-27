// The pictures of the game's two films (title and epilogue): 640 x 480 pixels on the disc, 320 x 240 on this screen.
//
// A film (THP) is a row of JPEG pictures, each on its own, with the brightness of every pixel and the two colours of
// every second one. JPEG describes blocks of 8 x 8 pixels as waves. Leaving out the finer half of the waves gives the
// block at half its size, so the brightness comes out at the screen's own size without a large picture in between, and
// the colours, stored at half the size, already have it. A block of colour is a tile of the PICA's memory, a block of
// brightness a quarter of one: they are written where the GPU reads them. The GPU puts the three together.
#ifndef WW_PORT_FILM_HPP
#define WW_PORT_FILM_HPP

#include "render/native_format.h"

#include <cstddef>
#include <cstdint>

namespace film {

constexpr unsigned kWidth = 320, kHeight = 240;
constexpr unsigned kDiscWidth = 2 * kWidth, kDiscHeight = 2 * kHeight;

// Brightness, blue and red side by side in one image; in linear memory, at a multiple of 128. The GPU must not be
// reading it while the next picture is decoded into it: render::drawn() tells.
struct alignas(native::kGpuAlign) Picture {
    Picture();                       // Only the image's record; the pixels stay as they are
    native::Image image;
    alignas(native::kGpuAlign) std::uint8_t pixels[1024 * 256];
};

class Decoder {
public:
    // Reads up to four bytes past the end of the data. False: not a picture as the disc's films have them, or a
    // damaged one; the picture is unfinished then. The caller sees to the CPU's cache (DCStoreRange).
    bool decode(const std::uint8_t* data, std::size_t size, Picture& picture);

private:
    static constexpr unsigned kLook = 10;      // Bits looked at at once
    // Codes for a value and the zeros in front of it. An entry of the table: bits 0-4 the length of code and value
    // together (0: a longer code), 8-11 the zeros, 12-15 the length of a value that is still to be read (then bits 0-4
    // are the code alone), 16-31 the value.
    struct Codes {
        std::uint32_t entry[1 << kLook];
        std::int32_t last[18];                 // The greatest code of each length, with ones behind it up to 16 bits
        std::int32_t offset[17];               // From a code of a length to its place among the symbols
        std::uint8_t count[16], symbol[256];   // What all this was made from
    };
    struct Bits { const std::uint8_t* data; std::uint32_t at, end; };

    bool codes(const std::uint8_t* counts, unsigned number, const std::uint8_t* end);
    void steps(unsigned part, const std::uint8_t* list);
    bool blocks(Bits bits, const std::uint8_t (&table)[3], std::uint8_t* pixels);
    static std::uint32_t next(Bits& bits, const Codes& codes);

    Codes codes_[4];                           // Table 0: the blocks' first values, their waves; table 1 the same
    std::int32_t step_[3][64];                 // Of brightness, blue and red, in the order of the data
    std::uint8_t list_[3][64];                 // What they were made from
    std::uint8_t made_ = 0, known_ = 0;        // Which of codes_ and of step_ hold something (bits)
};

// Draws a picture in the middle of the screen, at its own shape of 4 to 3. It changes viewport, scissor and plane.
void draw(const Picture& picture);

} // namespace film

#endif // WW_PORT_FILM_HPP
