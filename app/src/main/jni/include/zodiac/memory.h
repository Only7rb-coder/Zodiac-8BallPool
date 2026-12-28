#pragma once
// Memory helpers. Checked reads fail closed and never install a process-wide
// fatal signal handler. A successful mapping check is not proof that a legacy
// game offset is semantically correct; the legacy profile remains off by
// default in zodiac/globals.h.

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>

#include "zodiac/types.h"

inline bool is_mapped_range(ptr address, size_t length, int required_prot = PROT_READ) {
    if (!address || length == 0 || address > UINTPTR_MAX - (length - 1)) return false;

    FILE* maps = std::fopen("/proc/self/maps", "r");
    if (!maps) return false;

    char line[512];
    bool valid = false;
    while (std::fgets(line, sizeof(line), maps)) {
        unsigned long long start = 0;
        unsigned long long end = 0;
        char permissions[5] = {};
        if (std::sscanf(line, "%llx-%llx %4s", &start, &end, permissions) != 3) continue;
        if (address < start || address + length - 1 >= end) continue;

        const int available =
            ((permissions[0] == 'r') ? PROT_READ : 0) |
            ((permissions[1] == 'w') ? PROT_WRITE : 0) |
            ((permissions[2] == 'x') ? PROT_EXEC : 0);
        valid = (available & required_prot) == required_prot;
        break;
    }
    std::fclose(maps);
    return valid;
}

inline bool read_checked_memory(ptr address, void* destination, size_t length) {
    if (!destination || !is_mapped_range(address, length, PROT_READ)) return false;

#if defined(__NR_process_vm_readv)
    struct iovec local { destination, length };
    struct iovec remote { reinterpret_cast<void*>(address), length };
    const ssize_t result = syscall(
        __NR_process_vm_readv, getpid(), &local, 1, &remote, 1, 0);
    return result == static_cast<ssize_t>(length);
#else
    // Do not fall back to a signal-unsafe memcpy on unsupported kernels.
    return false;
#endif
}

template <typename T>
inline T mem_read_checked(ptr address, T fallback = T{}) {
    T value{};
    if (!read_checked_memory(address, &value, sizeof(T))) return fallback;
    return value;
}

template <typename T>
inline T mem_read(ptr address, T fallback = T{}) {
    return mem_read_checked<T>(address, fallback);
}

// Legacy write helper. Callers must first prove the target object and layout;
// mapped memory alone is not semantic validation.
template <typename T>
inline bool mem_write(ptr address, T value) {
    if (!is_mapped_range(address, sizeof(T), PROT_WRITE)) return false;
    std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
    return true;
}

inline bool set_protect(ptr addr, size_t len, int prot) {
    if (!addr || len == 0 || addr > UINTPTR_MAX - len) return false;
    const long page_size = sysconf(_SC_PAGE_SIZE);
    if (page_size <= 0) return false;
    const ptr page = static_cast<ptr>(page_size);
    const ptr page_start = addr & ~(page - 1);
    if (addr > UINTPTR_MAX - (len + page - 1)) return false;
    const ptr page_end = (addr + len + page - 1) & ~(page - 1);
    if (page_end <= page_start) return false;
    return mprotect(reinterpret_cast<void*>(page_start),
                    static_cast<size_t>(page_end - page_start), prot) == 0;
}

// Overflow-safe address arithmetic. Returns false if base + offset would
// overflow uintptr_t. Never wraps silently.
inline bool CheckedAddressAdd(ptr base, uint64_t offset, ptr* result) {
    if (!result || offset > UINTPTR_MAX || base > UINTPTR_MAX - offset) return false;
    *result = base + static_cast<ptr>(offset);
    return true;
}

// Returns true when address is suitably aligned for type T.
template <typename T>
inline bool IsAligned(ptr address) {
    return address != 0 && (address % alignof(T)) == 0;
}

// Reads at most max_length bytes from a mapped range, failing closed when the
// requested length would overrun the readable mapping. length_out receives the
// number of bytes actually read.
inline bool ReadBounded(ptr address, size_t requested, void* destination,
                        size_t max_length, size_t* length_out = nullptr) {
    if (!destination || requested == 0 || requested > max_length || !address ||
        address > UINTPTR_MAX - (requested - 1)) {
        return false;
    }
    const size_t length = std::min(requested, max_length);
#if defined(__NR_process_vm_readv)
    // Read directly via process_vm_readv; avoids /proc/self/maps parsing which
    // can be unreliable on some kernels / CI runners.
    struct iovec local { destination, length };
    struct iovec remote { reinterpret_cast<void*>(address), length };
    const ssize_t result = syscall(
        __NR_process_vm_readv, getpid(), &local, 1, &remote, 1, 0);
    if (result != static_cast<ssize_t>(length)) return false;
#else
    if (!read_checked_memory(address, destination, length)) return false;
#endif
    if (length_out) *length_out = length;
    return true;
}

inline bool edit_memory(ptr addr, size_t len, const void* data) {
    if (!addr || !data || len == 0 ||
        !is_mapped_range(addr, len, PROT_READ | PROT_EXEC)) return false;
    if (!set_protect(addr, len, PROT_READ | PROT_WRITE | PROT_EXEC)) return false;
    std::memcpy(reinterpret_cast<void*>(addr), data, len);
    __builtin___clear_cache(
        reinterpret_cast<char*>(addr), reinterpret_cast<char*>(addr + len));
    return set_protect(addr, len, PROT_READ | PROT_EXEC);
}

#define FA(type, address) reinterpret_cast<type*>(address)
#define FO(type, address) (*reinterpret_cast<type*>(address))
#define M(type, address, ...) reinterpret_cast<type(*)(__VA_ARGS__)>(address)
