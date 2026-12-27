// The small drawings that the original keeps inside its programs: grass, trees, flags, balls of light.
//
// The Mac's converter takes them out of the owner's disc and writes them into one file as native models and images
// (Tools/convert/src/parts.cpp has the list). The game's source asks for them by name.
#ifndef WW_PORT_PARTS_HPP
#define WW_PORT_PARTS_HPP

#include "render/native_format.h"

#include <cstddef>

namespace parts {

// The file, in linear memory at a multiple of native::kGpuAlign. It stays there.
bool use(const void* file, std::size_t size);

// What is not there is a model without a shape, a white image, and a line in the log.
const native::Model& model(const char* name);
const native::Image* image(const char* name);
// A piece of the original's own data that its programs kept inside: a font, a list of messages. Null when not there.
const void* data(const char* name);

// A model's one shape.
inline const native::Shape& shape(const native::Model& m) { return *reinterpret_cast<const native::Shape*>(reinterpret_cast<const char*>(&m) + m.shapes); }
inline const std::uint16_t* indices(const native::Model& m) { return reinterpret_cast<const std::uint16_t*>(reinterpret_cast<const char*>(&m) + shape(m).indices); }
// Of a model whose points the game moves: for each vertex, the numbers of its place and normal in the original's arrays.
inline const native::SourceIndex* sources(const native::Model& m) { return reinterpret_cast<const native::SourceIndex*>(reinterpret_cast<const char*>(&m) + shape(m).sources); }
// Its points as the original keeps them, three floats each: where the game starts from.
inline const float* places(const native::Model& m) { return reinterpret_cast<const float*>(reinterpret_cast<const char*>(&m) + m.positions); }

} // namespace parts

#endif // WW_PORT_PARTS_HPP
