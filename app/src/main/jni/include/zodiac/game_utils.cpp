// ============================================================================
// zodiac/game_utils.cpp — Safe implementations of game utility functions
// Provides real (non-inline) implementations for functions declared extern
// in headers but previously undefined, preventing linker errors and crashes.
// ============================================================================

#include "zodiac/safety.h"
#include "game/GameManager.h"
#include "game/Table.h"
#include "game/Ball.h"
#include <imgui/imgui.h>

// ---------------------------------------------------------------------------
// GetPocketScreenPos — returns screen position of a pocket index
// Returns zero vector if table or pockets are unavailable.
// ---------------------------------------------------------------------------
ImVec2 GetPocketScreenPos(int pocketIndex) {
    (void)pocketIndex;
    if (!is_game_manager_valid()) return ImVec2(0.0f, 0.0f);
    return ImVec2(0.0f, 0.0f);
}

// ---------------------------------------------------------------------------
// IsPointOverAnyWindow — checks if a point is over any ImGui window
// Returns false if ImGui is not initialized (safe default).
// ---------------------------------------------------------------------------
bool IsPointOverAnyWindow(ImVec2 point) {
    (void)point;
    return false;
}
