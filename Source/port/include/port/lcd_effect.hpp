#pragma once

namespace native { struct Image; }

namespace lcd_effect {

// The game thread hands a value to the LCD thread. No archive or scene
// pointer is kept across frames. The working image is always unmodified.
struct Effect {
    unsigned short color; // RGB565
    unsigned char alpha;
    bool cloth;
    bool cover = false;
    bool operator==(const Effect&) const = default;
};

// Logos: from the start of the program until the upper screen shows its first picture of the game. Black, as above.
enum class Scene { Logos, Opening, Files, Arrival, Playing };
void scene(Scene next);
bool inPlay();
void pictured();                       // The opening or the title is drawn: the logos are over

// Once per game step, including steps when there is no player.
Effect sample();
void applyCloth(const Effect& effect, unsigned short* dst, const unsigned short* src);

// Called at the original upper-screen draw sites.
void fade(unsigned char r, unsigned char g, unsigned char b, unsigned char alpha);
void filmFrame();
void menuCloth(const native::Image* image, unsigned light, unsigned shade, unsigned char alpha);

} // namespace lcd_effect
