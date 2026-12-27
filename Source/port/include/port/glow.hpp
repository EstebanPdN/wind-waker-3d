// Balls and beams of light around torches, lanterns and search lights: what lies inside such a body is lit evenly.
//
// The GameCube drew each body three times to count in the picture's alpha what lies inside, then coloured the whole
// screen by it. The 3DS's GPU has eight marks for every pixel, so two times are enough and the screen is left alone:
// a body's far side marks what lies before it, its near side lights what is marked and lies behind it. Bodies that do
// not cover each other on the screen share a mark and are drawn together.
#ifndef WW_PORT_GLOW_HPP
#define WW_PORT_GLOW_HPP

#include "render/render.hpp"

namespace glow {

// The bodies are closed and bulge everywhere outward; the parts file holds them as models for render::copies().
class Bodies {
public:
    enum class Into { Color, Alpha };    // Of the picture; its alpha has to be emptied first
    explicit Bodies(Into into) : into_(into) {}
    ~Bodies() { draw(); }
    Bodies(const Bodies&) = delete;
    Bodies& operator=(const Bodies&) = delete;

    // Between render::camera() and the next one. `key`: the body's address (port/moving.hpp); `color` is added.
    void add(const native::Model& body, const void* key, const float (*matrix)[4], const std::uint8_t (&color)[4]);
    // Lights what lies in the body and everything behind it.
    void addBehind(const native::Model& body, const void* key, const float (*matrix)[4], const std::uint8_t (&color)[4]);
    void draw();

private:
    struct Body {
        const native::Model* model;
        const void* key;
        const float (*matrix)[4];
        std::uint32_t color;
        float to[3], sine, cosine;       // The circle it covers: from the eye to its middle, and half its angle
        enum Way : std::uint8_t { Marked, Around, Behind } way; // Around: the eye is in it
    };
    static constexpr unsigned kMost = 64;
    void put(const native::Model&, const void*, const float (*)[4], const std::uint8_t (&)[4], bool behind);

    Body body_[kMost];
    unsigned count_{};
    Into into_;
};

} // namespace glow

#endif // WW_PORT_GLOW_HPP
