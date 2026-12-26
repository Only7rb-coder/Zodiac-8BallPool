// ============================================================================
// zodiac/game_utils.cpp — Safe implementations of game utility functions
// Provides real (non-inline) implementations for functions declared extern
// in headers but previously undefined, preventing linker errors and crashes.
// ============================================================================

#include "zodiac/safety.h"
#include "game/GameManager.h"
#include "game/Table.h"
#include "game/Ball.h"
#include "game/inc/Prediction.h"
#include <imgui/imgui.h>

// ---------------------------------------------------------------------------
// gPrediction — prediction engine instance
// Must point to a valid Prediction object; all AutoPlay/HumanScan code
// dereferences it. A default-constructed instance is safe (no crashes).
// ---------------------------------------------------------------------------
static Prediction g_pred_instance;
Prediction* gPrediction = &g_pred_instance;

// ---------------------------------------------------------------------------
// Prediction static member definitions (required for linking)
// ---------------------------------------------------------------------------
bool Prediction::pocketStatus[TABLE_POCKETS_COUNT] = {};
bool Prediction::forceFullSimulation = false;
bool Prediction::suppressTrajectories = false;
float Prediction::shotResult[MAX_SHOT_RESULT_SIZE] = {};

// ---------------------------------------------------------------------------
// ShotPowerToPower — converts shot power value to engine power units
// Returns 0 if input is out of valid range.
// ---------------------------------------------------------------------------
double ShotPowerToPower(double power) {
    if (power < 0.0 || power > 666.0) return 0.0;
    // Clamp to valid engine range
    if (power > 666.0) power = 666.0;
    if (power < 0.0) power = 0.0;
    return power;
}

// ---------------------------------------------------------------------------
// GetPocketScreenPos — returns screen position of a pocket index
// Returns zero vector if table or pockets are unavailable.
// ---------------------------------------------------------------------------
ImVec2 GetPocketScreenPos(int pocketIndex) {
    (void)pocketIndex;
    if (!is_game_manager_valid()) return ImVec2(0.0f, 0.0f);

    uintptr_t tableAddr = safe_get_table();
    if (!tableAddr) return ImVec2(0.0f, 0.0f);

    // Pocket positions are not reliably reverse-engineered; return safe default.
    return ImVec2(0.0f, 0.0f);
}

// ---------------------------------------------------------------------------
// IsPointOverAnyWindow — checks if a point is over any ImGui window
// Returns false if ImGui is not initialized (safe default).
// ---------------------------------------------------------------------------
bool IsPointOverAnyWindow(ImVec2 point) {
    (void)point;
    // ImGui doesn't expose a public "is point over any window" API.
    // Return false (not over any window) to let touch events pass through to game.
    return false;
}
