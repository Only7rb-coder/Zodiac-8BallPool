// Rendering entry points. The safe menu uses only independent Android input and
// never dereferences game objects or invokes prediction/automation code.

#include "menu.h"

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
#include "include/input.h"
#include "include/pointers.h"
#include "zodiac/safety.h"
#endif

#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <mutex>

static bool g_imguiReady = false;
static bool g_createdImguiContext = false;
static EGLContext g_imguiEglContext = EGL_NO_CONTEXT;
static std::mutex g_renderMutex;
static SafeMenuState g_safeMenu;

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

    // Preserve the validated non-recursive original call and one-context ImGui
    // ownership. Menu input never changes this EGL contract.
    {
        std::lock_guard<std::mutex> lock(g_renderMutex);
        if (UpdateSurfaceSize(dpy, surface)) __IMGUI__();
    }
    return original(dpy, surface);
}

void DrawFloatingButton(ImGuiIO& io);
inline void DrawCalculating();
bool IsExpired();
extern int64_t g_expiryTimestamp;

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
extern std::string g_Token;
extern std::string g_Auth;
extern bool DEBUG_BYPASS_LOGIN;
extern bool g_autoPlayCalculating;
#endif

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
#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    const float uiScale = 1.20f;
#else
    const float uiScale = SafeMenuScale(Width, Height);
#endif
    ImGui::GetStyle().ScaleAllSizes(uiScale);
    io.FontGlobalScale = uiScale;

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
#if !ZODIAC_ENABLE_LEGACY_GAME_CODE
    SafeMenuInputInitialize();
#endif
    LOGI("SetupImgui: ImGui initialized for one EGL context");
}

void __IMGUI__() {
    if (!g_imguiReady) {
        SetupImgui();
        if (!g_imguiReady) return;
    }
    if (g_imguiEglContext == EGL_NO_CONTEXT ||
        eglGetCurrentContext() != g_imguiEglContext) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame(Width, Height);
#if !ZODIAC_ENABLE_LEGACY_GAME_CODE
    SafeMenuProcessInput(g_safeMenu, io, Width, Height);
    ZodiacInspectionUpdate();
#endif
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
    // No authentication, remote gate, shared manager, offset, or game hook is
    // consulted by the safe menu stage.
    DrawFloatingButton(io);
    DrawMenu(io);
    if (!g_safeMenu.menuOpen) io.MouseDown[0] = false;
    SafeMenuSyncOverlay(g_safeMenu, Width, Height);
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

#if !ZODIAC_ENABLE_LEGACY_GAME_CODE
static void DrawInspectionRow(ZodiacInspectionFeature feature, const char* label) {
    const ZodiacInspectionSnapshot snapshot = ZodiacInspectionGetSnapshot(feature);
    bool requested = snapshot.requested;
    if (!snapshot.compiled) ImGui::BeginDisabled(true);
    if (ImGui::Checkbox(label, &requested)) {
        ZodiacInspectionSetRequested(feature, requested);
    }
    if (!snapshot.compiled) ImGui::EndDisabled();
    if (snapshot.active) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.15f, 1.0f, 0.60f, 1.0f), "ACTIVE");
    }
    ImGui::Indent(24.0f);
    ImGui::TextDisabled("%s", snapshot.detail);
    if (snapshot.address) {
        ImGui::TextDisabled("Address: %p  First mapping: %zu bytes",
                            reinterpret_cast<void*>(snapshot.address),
                            snapshot.mappingSize);
    }
    ImGui::Unindent(24.0f);
}

static void DrawInspectionControls() {
    ImGui::TextColored(ImVec4(0.15f, 0.80f, 1.0f, 1.0f),
                       "STAGE B  READ-ONLY INSPECTION");
    ImGui::TextWrapped("Compile availability and runtime switches are separate. Test one probe at a time; every switch starts OFF.");
    DrawInspectionRow(ZodiacInspectionFeature::Base,
                      "Validated runtime ELF / base probe");
    DrawInspectionRow(ZodiacInspectionFeature::GameManager,
                      "GameManager pointer probe");
    DrawInspectionRow(ZodiacInspectionFeature::Table, "Table inspection");
    DrawInspectionRow(ZodiacInspectionFeature::Balls, "Ball-list inspection");
    DrawInspectionRow(ZodiacInspectionFeature::VisualCue, "VisualCue inspection");
}
#endif

void DrawMenu(ImGuiIO& io) {
    (void)io;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    if (!draw) return;

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    draw->AddText(ImVec2(10, 10), IM_COL32(0, 255, 120, 255),
                  "Zodiac 8 Ball Pool - legacy profile enabled");
    return;
#else
    const ZodiacInspectionSnapshot baseInspection =
        ZodiacInspectionGetSnapshot(ZodiacInspectionFeature::Base);
    if (g_safeMenu.showStatus) {
        const float statusStep = 28.0f * g_safeMenu.uiScale;
        float statusY = 10.0f;
        draw->AddText(ImVec2(10, statusY), IM_COL32(0, 255, 120, 255),
                      "Zodiac injected - staged safe testing");
        statusY += statusStep;
        draw->AddText(ImVec2(10, statusY), IM_COL32(255, 210, 80, 255),
                      "Game features, writes, and native game hooks: disabled");
        statusY += statusStep;
        if (baseInspection.compiled) {
            draw->AddText(ImVec2(10, statusY),
                          baseInspection.active
                              ? IM_COL32(0, 255, 120, 255)
                              : IM_COL32(255, 210, 80, 255),
                          baseInspection.active
                              ? "Read-only base probe: ACTIVE"
                              : "Read-only base probe: available (runtime OFF)");
            statusY += statusStep;
        }
        const bool touchReady = SafeMenuInputIsReady();
        draw->AddText(ImVec2(10, statusY),
                      touchReady ? IM_COL32(0, 255, 120, 255)
                                 : IM_COL32(255, 120, 80, 255),
                      touchReady ? "Touch window: attached"
                                 : "Touch window: NOT ATTACHED");
    }
    if (!g_safeMenu.menuOpen) return;

    ImGui::SetNextWindowPos(ImVec2(g_safeMenu.panelX, g_safeMenu.panelY),
                            ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(g_safeMenu.panelWidth, g_safeMenu.panelHeight),
                             ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(g_safeMenu.opacity);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f * g_safeMenu.uiScale);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.10f, 0.95f, 0.55f, 0.85f));
    const bool visible = ImGui::Begin(
        "##ZodiacSafeMenu", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);
    if (visible) {
        ImGui::TextColored(ImVec4(0.15f, 1.0f, 0.60f, 1.0f),
                           "ZODIAC  STAGED TESTING");
        const float closeButtonWidth = 64.0f * g_safeMenu.uiScale;
        const float closeButtonHeight = 44.0f * g_safeMenu.uiScale;
        ImGui::SameLine(ImGui::GetWindowWidth() - closeButtonWidth -
                        12.0f * g_safeMenu.uiScale);
        if (ImGui::Button("X", ImVec2(closeButtonWidth, closeButtonHeight))) {
            g_safeMenu.menuOpen = false;
            g_safeMenu.draggingPanel = false;
        }
        ImGui::Separator();

        // Keep the title/close area fixed and make the body usable on smaller
        // displays. The independent Android touch window still clips input to
        // the complete panel rectangle.
        if (ImGui::BeginChild("##SafeMenuBody", ImVec2(0.0f, 0.0f), false)) {
            ImGui::TextWrapped("Drag the title bar or close with X. Menu input is independent of all game objects and legacy input hooks.");
            ImGui::BulletText("Rendering: validated game-ELF PLT hook");
            ImGui::BulletText("Touch input: independent Android overlay");
            ImGui::BulletText("Legacy game profile: not enabled");
            ImGui::Spacing();

            ImGui::Checkbox("Show safe-status overlay", &g_safeMenu.showStatus);
            ImGui::SliderFloat("Menu opacity", &g_safeMenu.opacity,
                               0.70f, 1.0f, "%.2f");
            if (ImGui::Button("Reset menu and button positions",
                              ImVec2(300.0f * g_safeMenu.uiScale,
                                     44.0f * g_safeMenu.uiScale))) {
                SafeMenuResetLayout(g_safeMenu, Width, Height);
            }
            ImGui::Spacing();
            ImGui::Separator();
            DrawInspectionControls();
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextDisabled("Stage C prediction/aim: DISABLED - no validated object state.");
            ImGui::TextDisabled("Stage D AutoPlay/HumanScan/writes/hooks: DISABLED.");
            ImGui::TextDisabled("Object gates never fall back to dormant legacy offsets.");
            ImGui::Spacing();
            if (ImGui::Button("Close menu",
                              ImVec2(170.0f * g_safeMenu.uiScale,
                                     44.0f * g_safeMenu.uiScale))) {
                g_safeMenu.menuOpen = false;
                g_safeMenu.draggingPanel = false;
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    if (!g_safeMenu.menuOpen) {
        g_safeMenu.draggingPanel = false;
        io.MouseDown[0] = false;
    }
#endif
}

void DrawFloatingButton(ImGuiIO& io) {
    (void)io;
#if !ZODIAC_ENABLE_LEGACY_GAME_CODE
    if (g_safeMenu.menuOpen) return;
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    if (!draw) return;

    const ImVec2 topLeft(g_safeMenu.buttonX, g_safeMenu.buttonY);
    const ImVec2 bottomRight(g_safeMenu.buttonX + g_safeMenu.buttonSize,
                             g_safeMenu.buttonY + g_safeMenu.buttonSize);
    const ImU32 fill = g_safeMenu.draggingButton
        ? IM_COL32(25, 180, 100, 245) : IM_COL32(15, 105, 70, 235);
    draw->AddRectFilled(topLeft, bottomRight, fill, 16.0f);
    draw->AddRect(topLeft, bottomRight, IM_COL32(70, 255, 165, 255), 16.0f, 0, 2.0f);

    const float fontSize = g_safeMenu.buttonSize * 0.46f;
    const char* label = "Z";
    ImFont* font = ImGui::GetFont();
    const ImVec2 textSize = font
        ? font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label)
        : ImVec2(fontSize * 0.6f, fontSize);
    draw->AddText(font, fontSize,
                  ImVec2(topLeft.x + (g_safeMenu.buttonSize - textSize.x) * 0.5f,
                         topLeft.y + (g_safeMenu.buttonSize - textSize.y) * 0.5f),
                  IM_COL32(255, 255, 255, 255), label);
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
