#pragma once
// Every file of the disc as the console wants it: models, tables, images, fonts and particle files in the port's own
// form, archives rebuilt around them, everything else as it is.
#include "bytes.hpp"
#include "native_model.hpp"
#include <string>

namespace ww::convert {

// path: "/res/Object/Link.arc". Archives and compressed streams are opened; nothing in the result is compressed.
Bytes nativeFile(const std::string& path, Bytes data, ConvertReport& report);

// One BFN file.
Bytes nativeFont(View v, const std::string& path);

} // namespace ww::convert
