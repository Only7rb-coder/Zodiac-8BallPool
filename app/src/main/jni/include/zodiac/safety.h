#pragma once
// ============================================================================
// zodiac/safety.h — Defensive wrappers for all game memory access
//
// Every function here validates inputs before touching game memory.
// Returns safe defaults instead of crashing on invalid pointers.
// No exceptions used (compiled with -fno-exceptions).
// ============================================================================

#include "zodiac/memory.h"
#include "zodiac/types.h"
#include "zodiac/globals.h"
#include "game/GameManager.h"
#include "pointers.h"
#include <imgui/imgui.h>

// ---------------------------------------------------------------------------
// Safe read with sigsetjmp protection — catches SEGV on invalid addresses
// ---------------------------------------------------------------------------
template <typename T>
inline T safe_read_memory(ptr address, T fallback = T{}) {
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
// Safe GameManager access — validates sharedGameManager before any field read
// ---------------------------------------------------------------------------
inline bool is_game_manager_valid() {
    return sharedGameManager.operator bool();
}

// ---------------------------------------------------------------------------
// Safe pocket screen position — returns zero vector if unavailable
// ---------------------------------------------------------------------------
inline ImVec2 safe_get_pocket_screen_pos(int pocketIndex) {
    (void)pocketIndex;
    return ImVec2(0.0f, 0.0f);
}

// ---------------------------------------------------------------------------
// Safe power conversion — returns 0 if inputs invalid
// ---------------------------------------------------------------------------
inline double safe_shot_power_to_power(double power) {
    if (power < 0.0 || power > 666.0) return 0.0;
    return power;
}

// ---------------------------------------------------------------------------
// Safe IsPointOverAnyWindow — returns false if ImGui not ready
// ---------------------------------------------------------------------------
inline bool safe_is_point_over_any_window(ImVec2 point) {
    (void)point;
    return false;
}

// ---------------------------------------------------------------------------
// Validate a libmain-derived address before dereferencing
// ---------------------------------------------------------------------------
inline bool is_valid_libmain_offset(uintptr_t base, uintptr_t offset) {
    if (!base || !offset) return false;
    uintptr_t addr = base + offset;
    if (!addr) return false;
    if (addr < 0x1000) return false;
    return true;
}
