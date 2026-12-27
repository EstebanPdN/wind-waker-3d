// Copies of images and meshes in the GPU's own memory.
//
// The GPU reads every texel its small cache does not hold, every vertex and every index from the memory that the
// processors and the screens share. Half of its own six megabytes is free. So what the game draws from its files gets a
// copy there, made by the transfer engine at the start of the picture after its first use, and is read from the copy.
//
// Only memory that a file was read into takes part: nobody writes there until it is given away again, and the renderer is
// told of both (render::fileLoaded, render::memoryTaken). What the game makes itself stays where it is.
#ifndef WW_RENDER_VIDEO_HPP
#define WW_RENDER_VIDEO_HPP

#include "device.hpp"

#include <vector>

namespace render {

class VideoMemory {
public:
    void start();                    // Takes what is left of the GPU's memory
    void stop();
    // A picture begins: forgets what the game gave away, and plans the copies for what was missing in the last one.
    void begin(unsigned pictures); // That the list or lists which follow are for
    // Where the GPU reads `bytes` from `p`: its copy, or the place itself.
    u32 image(const void* p, u32 bytes, bool fourBits);
    u32 mesh(const void* p, u32 bytes);

    // Room to draw into, taken from the copies; 0: there is none. Given back when the GPU has done with it.
    u32 aside(u32 bytes);
    void back(u32 at, u32 bytes) { give(at, bytes); }

    // To copy before the picture's first list.
    const device::Load* loads() const { return loads_; }
    unsigned loadCount() const { return loadCount_; }

    struct Numbers { unsigned images, meshes, imageBytes, meshBytes, freeBytes; };
    Numbers numbers() const { return numbers_; }

private:
    static constexpr u32 kGrain = 128;               // An image has to begin at a multiple of it
    static constexpr u32 kMeshBytes = 1536 * 1024;   // The most that meshes take
    static constexpr u32 kPictureBytes = 256 * 1024; // The most that one picture copies: a millisecond
    static constexpr unsigned kWishes = 48, kSlots = 2048, kPieces = 4;
    static constexpr u32 kIdle = 60;                 // Pictures after which a copy gives way to another

    struct Copy { u32 from, bytes, to, room, used; bool mesh; };
    struct Gap { u32 at, bytes; };
    struct Wish { u32 from, bytes; bool mesh; };

    Copy* find(u32 from);
    u32 address(const void* p, u32 bytes, bool mesh);
    void remember(unsigned copy);
    void rebuild();                  // The table of places, after copies went
    u32 take(u32 bytes);             // 0: no gap is large enough
    void give(u32 at, u32 bytes);
    template <class F> void drop(F&& which);

    void* piece_[kPieces]{};
    std::vector<Gap> gaps_;          // In the order of their places
    std::vector<Copy> copies_;
    std::uint16_t slot_[kSlots]{};   // Number of a copy + 1
    Wish wishes_[kWishes]{};
    unsigned wishCount_{};
    device::Load loads_[device::kMostLoads]{};
    unsigned loadCount_{};
    u32 stamp_{};
    Numbers numbers_{};
};

} // namespace render

#endif // WW_RENDER_VIDEO_HPP
