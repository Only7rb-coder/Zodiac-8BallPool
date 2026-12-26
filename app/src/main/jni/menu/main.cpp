// ============================================================================
// menu/main.cpp — Zodiac 8 Ball Pool UI implementation
//
// Contains the rendering entry points (__IMGUI__, DrawMenu, DrawESP, SetupImgui)
// that were previously in the monolithic menu.h.
// ============================================================================

#include "menu.h"
#include "include/input.h"
#include "include/pointers.h"
#include "zodiac/safety.h"

#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>

static bool g_imguiReady = false;
static EGLDisplay g_eglDpy = EGL_NO_DISPLAY;
static EGLSurface g_eglSurf = EGL_NO_SURFACE;

static bool UpdateSurfaceSize(EGLDisplay display, EGLSurface surface) {
    EGLint width = 0;
    EGLint height = 0;
    if (!eglQuerySurface(display, surface, EGL_WIDTH, &width) ||
        !eglQuerySurface(display, surface, EGL_HEIGHT, &height) ||
        width <= 0 || height <= 0) {
        return false;
    }
    Width = static_cast<int>(width);
    Height = static_cast<int>(height);
    screenCenter = {Width * 0.5, Height * 0.5};
    return true;
}

// ---------------------------------------------------------------------------
// eglSwapBuffers hook — calls ImGui render then the original eglSwapBuffers
// ---------------------------------------------------------------------------
typedef EGLBoolean (*EGLSwapBuffersFn)(EGLDisplay, EGLSurface);
EGLSwapBuffersFn _Draw = nullptr;

EGLBoolean Draw(EGLDisplay dpy, EGLSurface surface) {
    if (!_Draw) return EGL_FALSE;

    g_eglDpy = dpy;
    g_eglSurf = surface;

    // Run ImGui frame + render, then call only the saved original. Calling the
    // public eglSwapBuffers symbol here could recurse back into this hook.
    if (UpdateSurfaceSize(dpy, surface)) __IMGUI__();
    return _Draw(dpy, surface);
}

// ---------------------------------------------------------------------------
// Globals (defined here, one copy)
// ---------------------------------------------------------------------------

// Forward declarations (defined at end of file)
void DrawFloatingButton(ImGuiIO& io);
inline void DrawCalculating();
bool IsExpired();
extern std::string g_Token;
extern std::string g_Auth;
extern int64_t g_expiryTimestamp;
extern bool DEBUG_BYPASS_LOGIN;
extern bool g_autoPlayCalculating;

// ---------------------------------------------------------------------------
// SetupImgui — one-time ImGui + OpenGL3 backend initialization
// ---------------------------------------------------------------------------
void SetupImgui() {
    if (g_imguiReady) return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    // ImGui style
    ImGui::StyleColorsDark();

    // Platform + renderer backends
    ImGui_ImplAndroid_Init();
    ImGui_ImplOpenGL3_Init("#version 300 es");

    g_imguiReady = true;
    LOGI("SetupImgui: ImGui initialized");
}

// ---------------------------------------------------------------------------
// __IMGUI__ — per-frame render hook
// Called from the eglSwapBuffers hook each frame.
// ---------------------------------------------------------------------------
void __IMGUI__() {
    if (!g_imguiReady) SetupImgui();

    ImGuiIO& io = ImGui::GetIO();

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame(Width, Height);
    ImGui::NewFrame();

    // Install signal handlers if not already active
    if (!is_segv_handler_active()) setup_global_segv_handler();

    const QpRemotePanelSnapshot remoteGate = QpGetRemotePanelSnapshot();
    const bool remoteGateActive = remoteGate.available &&
        (!remoteGate.appEnabled || remoteGate.maintenance || remoteGate.forceUpdate);

    // Show login immediately while the control panel is queried in background.
    if (remoteGateActive) {
        DrawMenu(io);
    } else if (IsExpired()) {
        DrawExpired(io);
    } else if ((!g_Token.empty() && !g_Auth.empty() && g_Token == g_Auth) ||
               DEBUG_BYPASS_LOGIN) {
        DrawFloatingButton(io);
        DrawMenu(io);

        {
            SetNextWindowPos(ImVec2(Width * 0.5f, Height * 0.50f),
                             ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            PushStyleVar(ImGuiStyleVar_Alpha, 0.62f);
            Begin("##PoweredBy", nullptr,
                  ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                  ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                  ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                  ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
            TextColored(ImVec4(0.84f, 0.86f, 0.91f, 1.0f), "@WATANEngine");
            End();
            PopStyleVar();
            PopStyleColor();
        }

        if (g_autoPlayCalculating) DrawCalculating();
    } else {
        DrawLogin(io);
    }

    ImGui::EndFrame();
    ImGui::Render();

    // Draw ImGui draw data via OpenGL3
    ImDrawData* drawData = ImGui::GetDrawData();
    if (drawData) {
        ImGui_ImplOpenGL3_RenderDrawData(drawData);
    }
}

// ---------------------------------------------------------------------------
// DrawESP — in-game overlay (prediction lines, ESP, break predictor)
// ---------------------------------------------------------------------------
void DrawESP(ImDrawList* draw) {
    if (!draw) return;

    // Guard: libmain must be resolved before reading any game offsets.
    if (!libmain) return;

    // Use safe_read_memory with sigsetjmp protection — invalid offsets
    // won't crash the game; they just return 0.
    sharedUserInfo = safe_read_memory<uintptr_t>(libmain + 0x4e9feb8, 0);
    sharedMainManager = safe_read_memory<uintptr_t>(libmain + 0x4dde3e0, 0);
    sharedMenuManager = safe_read_memory<uintptr_t>(libmain + 0x4dfe838, 0);

    if (sharedMainManager && sharedMenuManager) {
        // UpdateAllTablesBreakProb();
        // DrawBreakPredictor(draw);
    }

    if (!sharedGameManager || !sharedGameManager.operator bool()) return;

    Table table = sharedGameManager.mTable;
    if (!table.operator bool()) return;

    auto visualCue = sharedGameManager.mVisualCue();
    if (!visualCue.operator bool()) {
        // VisualCue not available — skip AutoPlay to avoid crash
        return;
    }
    (void)visualCue;

    // AutoPlay update (aim assist / auto-play) — guarded by valid game state
    AutoPlay::Update();
}

// ---------------------------------------------------------------------------
// DrawMenu — main overlay menu (placeholder; full port in progress)
// ---------------------------------------------------------------------------
void DrawMenu(ImGuiIO& io) {
    (void)io;
    if (!sharedGameManager) return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;

    // Simple status overlay
    dl->AddText(ImVec2(10, 10), IM_COL32(0, 255, 120, 255),
                "Zodiac 8 Ball Pool — Menu Active");
}

// ---------------------------------------------------------------------------
// DrawLogin — login screen (placeholder)
// ---------------------------------------------------------------------------
void DrawLogin(ImGuiIO& io) {
    (void)io;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;
    dl->AddText(ImVec2(Width * 0.5f - 60, Height * 0.5f),
                IM_COL32(255, 255, 255, 255), "Login Required");
}

// ---------------------------------------------------------------------------
// DrawExpired — expiry screen (placeholder)
// ---------------------------------------------------------------------------
void DrawExpired(ImGuiIO& io) {
    (void)io;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;
    dl->AddText(ImVec2(Width * 0.5f - 80, Height * 0.5f),
                IM_COL32(255, 60, 60, 255), "MOD EXPIRED");
}

// ---------------------------------------------------------------------------
// DrawFloatingButton — floating side button (placeholder)
// ---------------------------------------------------------------------------
void DrawFloatingButton(ImGuiIO& io) {
    (void)io;
    // Minimal implementation; full port pending.
}

// ---------------------------------------------------------------------------
// DrawCalculating — auto-play calculating overlay (placeholder)
// ---------------------------------------------------------------------------
inline void DrawCalculating() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (!dl) return;
    dl->AddText(ImVec2(10, 40), IM_COL32(255, 255, 0, 255),
                "Calculating shot...");
}

// ---------------------------------------------------------------------------
// IsExpired — check license expiry
// ---------------------------------------------------------------------------
bool IsExpired() {
    if (g_expiryTimestamp > 0) {
        int64_t now = (int64_t)time(nullptr);
        if (now >= g_expiryTimestamp) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Stub implementations for forward-referenced symbols
// (These keep the build working while the full menu is ported)
// ---------------------------------------------------------------------------
// Set to true to skip the login page for testing.
bool DEBUG_BYPASS_LOGIN = true;
int64_t g_expiryTimestamp = 0;   // 0 = never expires
bool g_autoPlayCalculating = false;

// g_Token and g_Auth are defined in mod/keylogin.h

static void DrawAutoQueue() { /* stub */ }
static void DrawToggleButton(bool) { /* stub */ }
