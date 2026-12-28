#pragma once
// Compatibility checked-read API. The previous implementation installed
// SIGSEGV/SIGABRT/SIGBUS handlers and called _exit(1) for faults originating
// anywhere in the game. It also used one global sigjmp buffer across threads.
// Both behaviors could terminate or corrupt an otherwise healthy process.

#include <cstdint>
#include "zodiac/memory.h"

template <typename T>
inline T safe_read(ptr address, T fallback = T{}) {
    return mem_read_checked<T>(address, fallback);
}
