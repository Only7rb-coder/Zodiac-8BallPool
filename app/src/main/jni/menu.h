#pragma once
// ============================================================================
// menu.h — Zodiac 8 Ball Pool UI (cleaned, modular)
// ============================================================================
// Core entry points:
//   __IMGUI__()   — per-frame ImGui render hook (called from eglSwapBuffers)
//   DrawMenu(io)  — main overlay menu
//   SetupImgui()  — one-time ImGui + OpenGL3 backend init
// ============================================================================

#include "include/includes.h"
#include "include/java.h"
#include "include/ArabicFix.h"

// The menu-only translation unit must not even see legacy game declarations.
// They are available only to an explicitly enabled legacy profile build.
#if ZODIAC_ENABLE_LEGACY_GAME_CODE
#include "game.h"
#include "game/inc/PocketEffect.h"
#include "game/inc/ImpactEffect.h"
#include "game/Ruleset.h"
#include "game/inc/AutoPlay.h"
#endif

#include "imgui/inc/8bp.h"
#include <imgui/imgui.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <ctime>
#include <cmath>
#include <sstream>
#include <cfloat>
#include <chrono>
#include <map>
#include <vector>
#include <string>
#include <thread>
#include <algorithm>
#include <cstdint>

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
#include "mod/keylogin.h"
#include "mod/remote_panel.h"
#endif
#include "menu/icons.h"        // extern declarations for embedded icon assets
#include "menu/draw.h"         // drawing helpers (gradients, neon, text)
#include "menu/safe_input.h"   // independent menu-only Android input bridge
#include "menu/staged_inspection.h" // independent, gated read-only probes

using namespace ImGui;
using namespace std;

// ---------------------------------------------------------------------------
// Forward declarations
// ---------------------------------------------------------------------------
void SetupImgui();
void __IMGUI__();
void DrawMenu(ImGuiIO& io);
void DrawESP(ImDrawList* draw);
void DrawLogin(ImGuiIO& io);
void DrawExpired(ImGuiIO& io);

// ---------------------------------------------------------------------------
// Login gate — set once keylogin succeeds
// ---------------------------------------------------------------------------
extern std::atomic<long long> g_ExpiryTime;

// ---------------------------------------------------------------------------
// Optional UI sound (best-effort; never blocks menu/login)
// ---------------------------------------------------------------------------
static inline void PlayUiSound(int kind = 0) {
    if (!VM) return;
    JNIEnv* env = GetJNIEnv();
    if (!env) return;
    jclass activity = FindClass(env, "com.zodiac.eightballpool.mod.MainActivity");
    if (!activity) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }
    jmethodID method = env->GetStaticMethodID(activity, "playUiSound", "(I)V");
    if (method) env->CallStaticVoidMethod(activity, method, static_cast<jint>(kind));
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(activity);
}

// ---------------------------------------------------------------------------
// Localization helper (EN / AR)
// ---------------------------------------------------------------------------
static inline const char* L(const char* en, const char* ar) {
    (void)ar;
    return en;
}
