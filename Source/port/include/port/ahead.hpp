// Asks for memory that will be needed soon. The Old 3DS has no second cache: a line that is not in the 16 KB of the
// first takes some sixty cycles, and a processor that has asked for it early goes on in the meantime. It changes nothing
// else, and any address will do, even one that is not there. A few lines at a time: only so many can be on their way.
#ifndef WW_PORT_AHEAD_HPP
#define WW_PORT_AHEAD_HPP

namespace port {

constexpr unsigned kLine = 32;               // Bytes of the ARM11's cache lines

// The `Lines` lines from `at` + `Offset` on.
template <unsigned Offset, unsigned Lines = 1> [[gnu::always_inline]] inline void ahead(const void* at) {
    for (unsigned i = 0; i < Lines; ++i) __builtin_prefetch(static_cast<const char*>(at) + Offset + i * kLine);
}

} // namespace port

#endif // WW_PORT_AHEAD_HPP
