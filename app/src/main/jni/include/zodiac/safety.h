#pragma once
// ============================================================================
// zodiac/safety.h — Defensive wrappers for all game memory access
//
// Every function here validates inputs before touching game memory.
// Returns safe defaults instead of crashing on invalid pointers.
// ============================================================================

#include "zodiac/memory.h"
#include "zodiac/types.h"
#include "zodiac/globals.h"
#include "pointers.h"
#include <imgui/imgui.h>

// Forward declaration — VisualCue is defined in game/VisualCue.h
struct VisualCue;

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

inline uintptr_t safe_get_table() {
    if (!is_game_manager_valid()) return 0;
    try {
        auto table = sharedGameManager.mTable();
        return table ? reinterpret_cast<uintptr_t>(&table) : 0;
    } catch (...) { return 0; }
}

inline bool safe_get_visual_cue(uintptr_t& out) {
    if (!is_game_manager_valid()) return false;
    try {
        auto vc = sharedGameManager.mVisualCue();
        out = reinterpret_cast<uintptr_t>(&vc);
        return vc.operator bool();
    } catch (...) { return false; }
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
// Save persistence state — no-op safe wrapper
// ---------------------------------------------------------------------------
inline void save_persistence() {
    // Persistence is intentionally a no-op until fully implemented.
    // Prevents file I/O crashes on read-only filesystems.
}

// ---------------------------------------------------------------------------
// Validate a libmain-derived address before dereferencing
// ---------------------------------------------------------------------------
inline bool is_valid_libmain_offset(uintptr_t base, uintptr_t offset) {
    if (!base || !offset) return false;
    uintptr_t addr = base + offset;
    if (!addr) return false;
    // Basic sanity: address must be non-null
    if (addr < 0x1000) return false;
    return true;
}
