#pragma once
// Defensive wrappers for legacy game access. These wrappers avoid invalid
// reads; they cannot prove that an outdated game offset has the same meaning.

#include "zodiac/memory.h"
#include "zodiac/types.h"
#include "zodiac/globals.h"
#include "game/GameManager.h"
#include "pointers.h"
#include <imgui/imgui.h>

template <typename T>
inline T safe_read_memory(ptr address, T fallback = T{}) {
    return mem_read_checked<T>(address, fallback);
}

inline bool is_game_manager_valid() {
    // Do not dereference the Objective-C metadata here. Even an instance that
    // passes this non-null check still requires a validated object layout.
    return sharedGameManager.instance != 0;
}

inline ImVec2 safe_get_pocket_screen_pos(int pocketIndex) {
    (void)pocketIndex;
    return ImVec2(0.0f, 0.0f);
}

inline double safe_shot_power_to_power(double power) {
    if (power < 0.0 || power > 666.0) return 0.0;
    return power;
}

inline bool safe_is_point_over_any_window(ImVec2 point) {
    (void)point;
    return false;
}

inline bool is_valid_libmain_offset(uintptr_t base, uintptr_t offset) {
    if (!base || !offset || base > UINTPTR_MAX - offset) return false;
    const uintptr_t address = base + offset;
    // This only rejects unmapped/non-executable addresses. It is not an ELF
    // signature or semantic function check and must not enable legacy code.
    return is_mapped_range(address, sizeof(uint32_t), PROT_READ | PROT_EXEC);
}
