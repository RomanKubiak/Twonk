/// @file
/// @brief Host stub for the external PSRAM: plain heap, never freed (as on the
/// board, where Psram::alloc is a bump allocator with no free).
#include "Psram.hpp"

#include <cstdlib>

namespace odyssey {

std::size_t Psram::total = 8u << 20;
std::size_t Psram::used = 0;

std::size_t Psram::init(unsigned) { return total; }

void* Psram::alloc(std::size_t bytes) {
    used += bytes;
    return std::calloc(1, bytes);
}

}  // namespace odyssey
