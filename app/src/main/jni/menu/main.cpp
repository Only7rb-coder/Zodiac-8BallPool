// Rendering entry points. Default safe mode draws an injection diagnostic and
// never dereferences game objects or invokes prediction/automation code.

#include "menu.h"
#include "include/input.h"
#include "include/pointers.h"
#include "zodiac/safety.h"

#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <mutex>

static bool g_imguiReady = false;
static bool g_createdImguiContext = false;
static EGLContext g_imguiEglContext = EGL_NO_CONTEXT;
static std::mutex g_renderMutex;

static bool UpdateSurfaceSize(EGLDisplay display, EGLSurface surface) {
    EGLint width = 0;
    EGLint height = 0;
    if (!eglQuerySurface(display, surface, EGL_WIDTH, &width) ||
        !eglQuerySurface(display, surface, EGL_HEIGHT, &height) ||
        width <= 0 || height <= 0 || width > 16384 || height > 16384) {
        return false;
    }
    Width = static_cast<int>(width);
    Height = static_cast<int>(height);
    screenCenter = {Width * 0.5, Height * 0.5};
    return true;
}

typedef EGLBoolean (*EGLSwapBuffersFn)(EGLDisplay, EGLSurface);
EGLSwapBuffersFn _Draw = nullptr;

EGLBoolean Draw(EGLDisplay dpy, EGLSurface surface) {
    EGLSwapBuffersFn original = _Draw;
    if (!original) return EGL_FALSE;
    if (dpy == EGL_NO_DISPLAY || surface == EGL_NO_SURFACE ||
        eglGetCurrentContext() == EGL_NO_CONTEXT || eglGetCurrentDisplay() != dpy) {
        return original(dpy, surface);
    }

    // ImGui is not thread-safe. Serialize setup/frame generation when a game
    // uses more than one EGL thread, and always call the saved original rather
    // than recursing through the public hooked symbol.
    {
        std::lock_guard<std::mutex> lock(g_renderMutex);
        if (UpdateSurfaceSize(dpy, surface)) __IMGUI__();
    }
    return original(dpy, surface);
}

void DrawFloatingButton(ImGuiIO& io);
inline void DrawCalculating();
bool IsExpired();
extern std::string g_Token;
extern std::string g_Auth;
extern int64_t g_expiryTimestamp;
extern bool DEBUG_BYPASS_LOGIN;
extern bool g_autoPlayCalculating;

void SetupImgui() {
    if (g_imguiReady) return;

    IMGUI_CHECKVERSION();
    if (!ImGui::GetCurrentContext()) {
        ImGui::CreateContext();
        g_createdImguiContext = true;
    }
    if (!ImGui::GetCurrentContext()) return;

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui::StyleColorsDark();

    const bool androidReady = ImGui_ImplAndroid_Init();
    const bool openGlReady = androidReady && ImGui_ImplOpenGL3_Init("#version 300 es");
    if (!openGlReady) {
        if (androidReady) ImGui_ImplAndroid_Shutdown();
        if (g_createdImguiContext) {
            ImGui::DestroyContext();
            g_createdImguiContext = false;
        }
        bImguiSetup = false;
        LOGW("SetupImgui: backend initialization failed; overlay disabled");
        return;
    }

    g_imguiEglContext = eglGetCurrentContext();
    g_imguiReady = true;
    bImguiSetup = true;
    LOGI("SetupImgui: ImGui initialized for one EGL context");
}

void __IMGUI__() {
    if (!g_imguiReady) {
        SetupImgui();
        if (!g_imguiReady) return;
    }
    // Backend objects belong to the context used during initialization. If the
    // game replaces its GL context, skip the overlay instead of rendering with
    // stale backend resources.
    if (g_imguiEglContext == EGL_NO_CONTEXT ||
        eglGetCurrentContext() != g_imguiEglContext) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame(Width, Height);
    ImGui::NewFrame();

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    const QpRemotePanelSnapshot remoteGate = QpGetRemotePanelSnapshot();
    const bool remoteGateActive = remoteGate.available &&
        (!remoteGate.appEnabled || remoteGate.maintenance || remoteGate.forceUpdate);

    if (remoteGateActive) {
        DrawMenu(io);
    } else if (IsExpired()) {
        DrawExpired(io);
    } else if (logged_in || DEBUG_BYPASS_LOGIN) {
        DrawFloatingButton(io);
        DrawMenu(io);
        if (g_autoPlayCalculating) DrawCalculating();
    } else {
        DrawLogin(io);
    }
#else
    // Injection proof must not depend on authentication, remote availability,
    // sharedGameManager, or any version-specific game offset.
    DrawMenu(io);
#endif

    ImGui::EndFrame();
    ImGui::Render();
    if (ImDrawData* drawData = ImGui::GetDrawData()) {
        ImGui_ImplOpenGL3_RenderDrawData(drawData);
    }
}

void DrawESP(ImDrawList* draw) {
#if !ZODIAC_ENABLE_LEGACY_GAME_CODE
    (void)draw;
#else
    if (!draw || !libmain) return;

    sharedUserInfo = safe_read_memory<uintptr_t>(libmain + 0x4e9feb8, 0);
    sharedMainManager = safe_read_memory<uintptr_t>(libmain + 0x4dde3e0, 0);
    sharedMenuManager = safe_read_memory<uintptr_t>(libmain + 0x4dfe838, 0);

    const uintptr_t manager = g_gameManagerInstance.load(std::memory_order_acquire);
    if (!manager) return;
    sharedGameManager = GameManager(manager);
    if (!sharedGameManager || !sharedGameManager.operator bool()) return;

    Table table = sharedGameManager.mTable;
    if (!table.operator bool()) return;
    auto visualCue = sharedGameManager.mVisualCue();
    if (!visualCue.operator bool()) return;
    AutoPlay::Update();
#endif
}

void DrawMenu(ImGuiIO& io) {
    (void)io;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    if (!draw) return;

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    draw->AddText(ImVec2(10, 10), IM_COL32(0, 255, 120, 255),
                  "Zodiac 8 Ball Pool - legacy profile enabled");
#else
    draw->AddText(ImVec2(10, 10), IM_COL32(0, 255, 120, 255),
                  "Zodiac injected - safe mode");
    draw->AddText(ImVec2(10, 30), IM_COL32(255, 210, 80, 255),
                  "Game features disabled: offsets not validated");
#endif
}

void DrawLogin(ImGuiIO& io) {
    (void)io;
    if (ImDrawList* draw = ImGui::GetForegroundDrawList()) {
        draw->AddText(ImVec2(Width * 0.5f - 60, Height * 0.5f),
                      IM_COL32(255, 255, 255, 255), "Login Required");
    }
}

void DrawExpired(ImGuiIO& io) {
    (void)io;
    if (ImDrawList* draw = ImGui::GetForegroundDrawList()) {
        draw->AddText(ImVec2(Width * 0.5f - 80, Height * 0.5f),
                      IM_COL32(255, 60, 60, 255), "MOD EXPIRED");
    }
}

void DrawFloatingButton(ImGuiIO& io) {
    (void)io;
}

inline void DrawCalculating() {
    if (ImDrawList* draw = ImGui::GetForegroundDrawList()) {
        draw->AddText(ImVec2(10, 40), IM_COL32(255, 255, 0, 255),
                      "Calculating shot...");
    }
}

bool IsExpired() {
    return g_expiryTimestamp > 0 && static_cast<int64_t>(time(nullptr)) >= g_expiryTimestamp;
}

bool DEBUG_BYPASS_LOGIN = false;
int64_t g_expiryTimestamp = 0;
bool g_autoPlayCalculating = false;

static void DrawAutoQueue() {}
static void DrawToggleButton(bool) {}
