#pragma once
// ============================================================================
// include/pointers.h — Safe pointer access and crash-handling helpers
// ============================================================================

#include <csignal>
#include <csetjmp>
#include <cstdio>
#include <cstdint>
#include <string>
#include <atomic>

#include "include/includes.h"
#include "include/logger.h"
#include "zodiac/memory.h"

// ---------------------------------------------------------------------------
// Safe pointer dereference with optional signal-setjmp guard
// ---------------------------------------------------------------------------

static sigjmp_buf g_jump_buffer;
static volatile int g_jump_active = 0;

// Read a value at `address`, returning `fallback` on fault (uses sigsetjmp)
template <typename T>
inline T safe_read(ptr address, T fallback = T{}) {
    if (!address) return fallback;
    T result = fallback;
    g_jump_active = 1;
    if (!sigsetjmp(g_jump_buffer, 1)) {
        result = mem_read<T>(address, fallback);
    }
    g_jump_active = 0;
    return result;
}

// ---------------------------------------------------------------------------
// Signal handlers
// ---------------------------------------------------------------------------

static struct sigaction g_old_actions[_NSIG];

static void segv_handler(int sig) {
    if (g_jump_active) {
        siglongjmp(g_jump_buffer, 1);
        return;
    }
    // Best-effort: log and exit to avoid corrupting the target process.
    _exit(1);
}

static inline void setup_global_segv_handler() {
    struct sigaction new_action{};
    new_action.sa_handler = segv_handler;
    sigemptyset(&new_action.sa_mask);
    new_action.sa_flags = 0;
    sigaction(SIGSEGV, &new_action, nullptr);
    sigaction(SIGABRT, &new_action, nullptr);
    sigaction(SIGBUS,  &new_action, nullptr);
}

static inline bool is_segv_handler_active() {
    struct sigaction current{};
    sigaction(SIGSEGV, nullptr, &current);
    return current.sa_handler == segv_handler;
}

// ---------------------------------------------------------------------------
// Signal trace handler — placeholder for future crash-trace logging
// ---------------------------------------------------------------------------
static inline void SetupSignalTraceHandler() {
    // Reserved for future stack-trace-on-crash integration.
    // Currently a no-op to avoid pulling in unwind dependencies
    // that may not be available on all target devices.
}
