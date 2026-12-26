#pragma once
// ============================================================================
// zodiac/hooks.h — Inline hooking abstraction
//
// Uses And64InlineHook on aarch64, Substrate (MSHookFunction) on armeabi-v7a.
// ============================================================================

#include <android/log.h>

#if defined(__aarch64__)
    #include <And64InlineHook/And64InlineHook.hpp>
    #define Z_HOOK(addr, ret, name, ...)                                          \
        static ret (*_##name)(__VA_ARGS__);                                       \
        static ret name(__VA_ARGS__);                                             \
        static inline void hook_##name() {                                        \
            A64HookFunction(reinterpret_cast<void*>(addr),                      \
                            reinterpret_cast<void*>(name),                      \
                            reinterpret_cast<void**>(&_##name));                \
        }
#elif defined(__arm__)
    #include <Substrate/SubstrateHook.h>
    #define Z_HOOK(addr, ret, name, ...)                                          \
        static ret (*_##name)(__VA_ARGS__);                                       \
        static ret name(__VA_ARGS__);                                             \
        static inline void hook_##name() {                                        \
            MSHookFunction(reinterpret_cast<void*>(addr),                       \
                           reinterpret_cast<void*>(name),                       \
                           reinterpret_cast<void**>(&_##name));                 \
        }
#else
    #error "Unsupported architecture for inline hooking"
#endif

// Log a hook installation result
#define Z_LOG_HOOK(name, ok)                                                      \
    __android_log_print(ANDROID_LOG_INFO, "Zodiac", "Hook %s: %s",              \
                        #name, (ok) ? "OK" : "FAILED")
