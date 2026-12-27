#pragma once
// ============================================================================
// include/includes.h — Umbrella header (cleaned, modular)
//
// Pulls in the new zodiac core headers and provides backward-compatible
// macros for legacy code that still uses HOOK / DEFINES / M / F etc.
// ============================================================================

#include "zodiac/logger.h"     // LOGI, LOGD, LOGW, LOGE
#include "zodiac/types.h"      // ptr, DWORD, Point2D, etc.
#include "zodiac/globals.h"    // PACKAGE_NAME, libmain, logged_in, ...
#include "zodiac/memory.h"     // mem_read, mem_write, set_protect, edit_memory
#include "zodiac/hooks.h"      // Z_HOOK

#include <string>
#include <vector>
#include <map>
#include <set>
#include <list>
#include <deque>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <initializer_list>
#include <algorithm>
#include <regex>
#include <dlfcn.h>

#include "external/oxorany/oxorany.h"

using namespace std;

// ---------------------------------------------------------------------------
// Backward-compatible pointer / call macros
// ---------------------------------------------------------------------------
#define ptr uintptr_t
#define DWORD uintptr_t
#define ulong uint64_t
#define dword uint32_t
#define qword uint64_t

// Legacy lvalue field access for validated game objects. Untrusted addresses
// must use checked reads rather than this compatibility macro.
#define F(type, address) (*reinterpret_cast<type*>(address))

// Call a function at an address with args
#define M(type, address, ...) reinterpret_cast<type(*)(__VA_ARGS__)>(address)

// ---------------------------------------------------------------------------
// Backward-compatible HOOK macro (uses And64InlineHook on aarch64,
// Substrate (MSHookFunction) on armeabi-v7a).
//
//   HOOK(address, func)  — installs an inline hook, saving original as _func
// ---------------------------------------------------------------------------
#if defined(__aarch64__)
#define HOOK(pointer, func) ({                                                   \
    const uintptr_t _hook_address = reinterpret_cast<uintptr_t>(pointer);         \
    bool _hooked = false;                                                        \
    _##func = nullptr;                                                           \
    if (_hook_address && _hook_address != reinterpret_cast<uintptr_t>(func)) {    \
        A64HookFunction(reinterpret_cast<void*>(_hook_address),                   \
                        reinterpret_cast<void*>(func),                           \
                        reinterpret_cast<void**>(&_##func));                     \
        _hooked = (_##func != nullptr);                                          \
    }                                                                            \
    _hooked;                                                                     \
})
#elif defined(__arm__)
#define HOOK(pointer, func) ({                                                   \
    const uintptr_t _hook_address = reinterpret_cast<uintptr_t>(pointer);         \
    bool _hooked = false;                                                        \
    _##func = nullptr;                                                           \
    if (_hook_address && _hook_address != reinterpret_cast<uintptr_t>(func)) {    \
        MSHookFunction(reinterpret_cast<void*>(_hook_address),                    \
                       reinterpret_cast<void*>(func),                            \
                       reinterpret_cast<void**>(&_##func));                      \
        _hooked = (_##func != nullptr);                                          \
    }                                                                            \
    _hooked;                                                                     \
})
#else
#define HOOK(pointer, func) ({                                                   \
    const uintptr_t _hook_address = reinterpret_cast<uintptr_t>(pointer);         \
    bool _hooked = false;                                                        \
    if (_hook_address && _hook_address != reinterpret_cast<uintptr_t>(func)) {    \
        if (!_##func) {                                                          \
            _##func = reinterpret_cast<decltype(_##func)>(_hook_address);         \
        }                                                                        \
        _hooked = (_##func != nullptr);                                          \
    }                                                                            \
    _hooked;                                                                     \
})
#endif

// ---------------------------------------------------------------------------
// DEFINES macro — declares original function pointer (_func) and wrapper (func)
//   DEFINES(ret_type, func_name, arg_types...)
// ---------------------------------------------------------------------------
#define DEFINES(type, func, ...)                                               \
    static type (*_##func)(__VA_ARGS__);                                       \
    static type func(__VA_ARGS__)

// ---------------------------------------------------------------------------
// Utility helpers
// ---------------------------------------------------------------------------
static inline const char* rpart(const std::string& str, char c) {
    thread_local std::string result;
    size_t pos = str.rfind(c);
    result = (pos == std::string::npos) ? str : str.substr(pos + 1);
    return result.c_str();
}

static inline bool startswith(const std::string& str, const std::string& prefix) {
    return str.size() >= prefix.size() &&
           str.compare(0, prefix.size(), prefix) == 0;
}

static inline bool endswith(const char* str, const char* suffix) {
    if (!str || !suffix) return false;
    size_t sl = strlen(str), tl = strlen(suffix);
    if (tl > sl) return false;
    return strcmp(str + sl - tl, suffix) == 0;
}

static inline std::vector<std::string> split(const std::string& s,
                                              char delim = ' ') {
    std::vector<std::string> tokens;
    size_t last = s.find_first_not_of(delim, 0);
    size_t pos = s.find(delim, last);
    while (last != std::string::npos) {
        tokens.emplace_back(s.substr(last, pos - last));
        last = s.find_first_not_of(delim, pos);
        pos = s.find(delim, last);
    }
    return tokens;
}

// Read the process command line (/proc/self/cmdline)
static inline const char* getcmdline() {
    thread_local char buf[4096] = {};
    int fd = open("/proc/self/cmdline", O_RDONLY);
    if (fd < 0) return "";
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return "";
    buf[n] = '\0';
    return buf;
}

static inline void sleepm(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

static inline bool pthread(void (*func)(void)) {
    if (!func) return false;
    pthread_t t{};
    int result = pthread_create(&t, nullptr, [](void* arg) -> void* {
        auto f = reinterpret_cast<void (*)(void)>(arg);
        f();
        return nullptr;
    }, reinterpret_cast<void*>(func));
    if (result != 0) {
        LOGE("pthread_create failed: %d", result);
        return false;
    }
    pthread_detach(t);
    return true;
}

// Color constants (ImGui)
#define ARGB(a, r, g, b) ((r) | ((g) << 8) | ((b) << 16) | ((a) << 24))

#define WHITE  ImColor(255, 255, 255)
#define RED    ImColor(255, 0, 0)
#define GREEN  ImColor(0, 255, 0)
#define LIME   ImColor(0, 255, 0)
#define BLUE   ImColor(0, 0, 255)
#define BLACK  ImColor(0, 0, 0)
#define PURPLE ImColor(128, 0, 128)
#define GREY   ImColor(128, 128, 128)
#define YELLOW ImColor(255, 255, 0)
#define ORANGE ImColor(255, 165, 0)
#define CYAN   ImColor(0, 255, 255)

// Convenience loop macro
#define floop(s, e) for (int fi = (s); fi < (e); ++fi)
