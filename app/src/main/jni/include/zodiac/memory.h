#pragma once
// ============================================================================
// zodiac/memory.h — Safe memory read/write helpers and pointer macros
// ============================================================================

#include <cstring>
#include <cstdint>
#include <sys/mman.h>
#include <unistd.h>

#include "zodiac/types.h"

// Read a value at an address safely (returns default on null)
template <typename T>
inline T mem_read(ptr address, T fallback = T{}) {
    if (!address) return fallback;
    T value{};
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(T));
    return value;
}

// Write a value at an address safely (returns false on null)
template <typename T>
inline bool mem_write(ptr address, T value) {
    if (!address) return false;
    std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
    return true;
}

// Change page protection for a memory region
inline bool set_protect(ptr addr, size_t len, int prot) {
    const long page_size = sysconf(_SC_PAGE_SIZE);
    if (page_size <= 0) return false;
    ptr page_start = addr & ~(page_size - 1);
    ptr page_end = (addr + len + page_size - 1) & ~(page_size - 1);
    size_t size = static_cast<size_t>(page_end - page_start);
    return mprotect(reinterpret_cast<void*>(page_start), size, prot) == 0;
}

// Read-modify-write with temporary RWX (use sparingly)
inline bool edit_memory(ptr addr, size_t len, const void* data) {
    if (!addr || !data || len == 0) return false;
    if (!set_protect(addr, len, PROT_READ | PROT_WRITE | PROT_EXEC)) return false;
    std::memcpy(reinterpret_cast<void*>(addr), data, len);
    if (!set_protect(addr, len, PROT_READ | PROT_EXEC)) return false;
    return false; // caller can check errno if needed
}

// Convenience pointer cast macros (type-safe where possible)
#define FA(type, address) reinterpret_cast<type*>(address)
#define FO(type, address) (*reinterpret_cast<type*>(address))

// Call a function at an address
#define M(type, address, ...) reinterpret_cast<type(*)(__VA_ARGS__)>(address)
