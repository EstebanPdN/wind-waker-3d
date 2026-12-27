// Which parts of the program run often. A build with the CMake option WW_TRAIN counts every branch while a plan plays
// the game; the plan's word "training" writes the counts to training.gcfn. Tools/3ds/training.py brings them into the
// form that the compiler reads for the real build (option WW_TRAINED): what runs often is put together and in the best
// order, what never runs lies apart.
#include "port/host.hpp"
#include "port/log.hpp"

#ifndef WW_TRAIN

namespace os {
bool saveTraining() { return port::log("training: this build does not count\n"), false; }
}

#else

#include <cstdio>
#include <cstdlib>
// The compiler's header does not say that these are C functions.
extern "C" {
#include <gcov.h>
}
#include <string>

extern "C" const struct gcov_info* const __start_gcov_info[];
extern "C" const struct gcov_info* const __stop_gcov_info[];

namespace os {
namespace {

std::FILE* gFile;
bool gGood;

void write(const void* bytes, unsigned size, void*) { gGood = std::fwrite(bytes, 1, size, gFile) == size && gGood; }
void name(const char* path, void* arg) { __gcov_filename_to_gcfn(path, write, arg); }
void* memory(unsigned size, void*) { return std::malloc(size); }

} // namespace

bool saveTraining() {
    gFile = std::fopen((std::string(folder()) + "/out/training.gcfn").c_str(), "wb");
    if (!gFile) return false;
    static char buffer[64 * 1024];
    std::setvbuf(gFile, buffer, _IOFBF, sizeof buffer);
    gGood = true;
    unsigned units = 0;
    for (const gcov_info* const* info = __start_gcov_info; info != __stop_gcov_info; ++info, ++units) __gcov_info_to_gcda(*info, name, write, memory, nullptr);
    const long size = std::ftell(gFile);
    gGood = std::fclose(gFile) == 0 && gGood;
    port::log("training: %u units, %ld bytes %s\n", units, size, gGood ? "saved" : "could not be saved");
    return gGood;
}

} // namespace os

#endif // WW_TRAIN
