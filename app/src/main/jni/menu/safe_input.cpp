#include "menu/safe_input.h"
#include "menu/menu_overlay_dex.h"
#include "menu/persistence.h"
#include "zodiac/globals.h"

#include <jni.h>
#include <android/log.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <mutex>

extern JavaVM* VM;

#ifndef ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_DIAGNOSTIC_LOGGING 0
#endif
#if ZODIAC_DIAGNOSTIC_LOGGING
#define SAFE_MENU_DIAG(...) \
    __android_log_print(ANDROID_LOG_INFO, "ZodiacMenu", __VA_ARGS__)
#else
#define SAFE_MENU_DIAG(...) ((void)0)
#endif

namespace {

constexpr int SOURCE_BUTTON = 1;
constexpr int SOURCE_PANEL = 2;
constexpr int ACTION_DOWN = 0;
constexpr int ACTION_UP = 1;
constexpr int ACTION_MOVE = 2;
constexpr int ACTION_CANCEL = 3;
constexpr size_t MAX_PENDING_TOUCH_EVENTS = 128;

struct SafeTouchEvent {
    int source = 0;
    int action = ACTION_CANCEL;
    float x = 0.0f;
    float y = 0.0f;
};

std::mutex g_eventMutex;
std::deque<SafeTouchEvent> g_events;
bool g_resetInputOnDrain = false;
int g_activeTouchSource = 0;

jobject g_dexBuffer = nullptr;
jobject g_dexClassLoader = nullptr;
jclass g_overlayClass = nullptr;
jobject g_overlay = nullptr;
jmethodID g_createOverlay = nullptr;
jmethodID g_syncOverlay = nullptr;
jmethodID g_isOverlayActive = nullptr;
bool g_inputReady = false;
bool g_touchViewActive = false;

jboolean SafeMenuNativeTouch(JNIEnv* env, jclass, jint source, jint action,
                             jfloat x, jfloat y, jlong eventTime);

float ClampFloat(float value, float minimum, float maximum) {
    if (maximum < minimum) maximum = minimum;
    return std::max(minimum, std::min(value, maximum));
}

void ClampLayout(SafeMenuState& state, int screenWidth, int screenHeight) {
    const float width = static_cast<float>(std::max(screenWidth, 1));
    const float height = static_cast<float>(std::max(screenHeight, 1));
    state.uiScale = SafeMenuScale(screenWidth, screenHeight);
    state.buttonSize = ClampFloat(state.buttonSize, 48.0f,
                                  std::max(48.0f, std::min(width, height) * 0.25f));
    state.panelWidth = ClampFloat(state.panelWidth, 1.0f, width);
    state.panelHeight = ClampFloat(state.panelHeight, 1.0f, height);
    state.buttonX = ClampFloat(state.buttonX, 0.0f, width - state.buttonSize);
    state.buttonY = ClampFloat(state.buttonY, 0.0f, height - state.buttonSize);
    state.panelX = ClampFloat(state.panelX, 0.0f, width - state.panelWidth);
    state.panelY = ClampFloat(state.panelY, 0.0f, height - state.panelHeight);
}

JNIEnv* AcquireMenuEnv() {
    if (!VM) return nullptr;
    JNIEnv* env = nullptr;
    const jint status = VM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (status == JNI_OK) return env;
    if (status != JNI_EDETACHED) return nullptr;
    if (VM->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
    // The game's render thread lives for the process lifetime. Keeping this
    // attachment avoids repeatedly attaching/detaching on every frame.
    return env;
}

bool ClearJniFailure(JNIEnv* env, const char* stage) {
    if (env && env->ExceptionCheck()) {
#if ZODIAC_DIAGNOSTIC_LOGGING
        env->ExceptionDescribe();
#endif
        env->ExceptionClear();
        SAFE_MENU_DIAG("JNI stage failed: %s", stage);
        return true;
    }
    return false;
}

void ClearLoadedOverlay(JNIEnv* env) {
    if (!env) return;
    if (g_overlay) env->DeleteGlobalRef(g_overlay);
    if (g_overlayClass) env->DeleteGlobalRef(g_overlayClass);
    if (g_dexClassLoader) env->DeleteGlobalRef(g_dexClassLoader);
    if (g_dexBuffer) env->DeleteGlobalRef(g_dexBuffer);
    g_overlay = nullptr;
    g_overlayClass = nullptr;
    g_dexClassLoader = nullptr;
    g_dexBuffer = nullptr;
    g_createOverlay = nullptr;
    g_syncOverlay = nullptr;
    g_isOverlayActive = nullptr;
    g_inputReady = false;
    g_touchViewActive = false;
}

bool LoadOverlayClass(JNIEnv* env) {
    if (g_overlayClass && g_createOverlay) return true;
    if (!env || env->PushLocalFrame(64) != JNI_OK) return false;

    auto fail = [env](const char* stage) {
        ClearJniFailure(env, stage);
        ClearLoadedOverlay(env);
        env->PopLocalFrame(nullptr);
        return false;
    };

    jobject buffer = env->NewDirectByteBuffer(
        const_cast<std::uint8_t*>(kZodiacMenuOverlayDex),
        static_cast<jlong>(kZodiacMenuOverlayDexSize));
    if (!buffer || ClearJniFailure(env, "NewDirectByteBuffer")) {
        return fail("NewDirectByteBuffer");
    }

    jclass classLoaderClass = env->FindClass("java/lang/ClassLoader");
    if (!classLoaderClass) return fail("find ClassLoader");
    jmethodID getSystemLoader = env->GetStaticMethodID(
        classLoaderClass, "getSystemClassLoader", "()Ljava/lang/ClassLoader;");
    if (!getSystemLoader) return fail("getSystemClassLoader");
    jobject parentLoader = env->CallStaticObjectMethod(classLoaderClass, getSystemLoader);
    if (ClearJniFailure(env, "system class loader")) return fail("system class loader");

    jclass memoryLoaderClass = env->FindClass("dalvik/system/InMemoryDexClassLoader");
    if (!memoryLoaderClass) return fail("find InMemoryDexClassLoader (requires Android 8+)");
    jmethodID memoryLoaderConstructor = env->GetMethodID(
        memoryLoaderClass, "<init>", "(Ljava/nio/ByteBuffer;Ljava/lang/ClassLoader;)V");
    if (!memoryLoaderConstructor) return fail("InMemoryDexClassLoader constructor");
    jobject loader = env->NewObject(
        memoryLoaderClass, memoryLoaderConstructor, buffer, parentLoader);
    if (!loader || ClearJniFailure(env, "create InMemoryDexClassLoader")) {
        return fail("create InMemoryDexClassLoader");
    }

    jmethodID loadClass = env->GetMethodID(
        classLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    if (!loadClass) return fail("ClassLoader.loadClass");
    jstring className = env->NewStringUTF("com.zodiac.menu.ZodiacMenuOverlay");
    if (!className) return fail("overlay class name");
    jclass overlayClass = static_cast<jclass>(
        env->CallObjectMethod(loader, loadClass, className));
    if (!overlayClass || ClearJniFailure(env, "load embedded overlay class")) {
        return fail("load embedded overlay class");
    }

    JNINativeMethod nativeMethods[] = {
        {const_cast<char*>("safeNativeTouch"),
         const_cast<char*>("(IIFFJ)Z"),
         reinterpret_cast<void*>(&SafeMenuNativeTouch)}
    };
    if (env->RegisterNatives(overlayClass, nativeMethods, 1) != JNI_OK ||
        ClearJniFailure(env, "register safe touch callback")) {
        return fail("register safe touch callback");
    }
    jmethodID create = env->GetStaticMethodID(
        overlayClass, "create", "()Lcom/zodiac/menu/ZodiacMenuOverlay;");
    if (!create) return fail("find overlay create method");

    g_dexBuffer = env->NewGlobalRef(buffer);
    g_dexClassLoader = env->NewGlobalRef(loader);
    g_overlayClass = static_cast<jclass>(env->NewGlobalRef(overlayClass));
    g_createOverlay = create;
    if (!g_dexBuffer || !g_dexClassLoader || !g_overlayClass) {
        return fail("retain embedded overlay globals");
    }

    env->PopLocalFrame(nullptr);
    SAFE_MENU_DIAG("Embedded independent touch helper loaded");
    return true;
}

bool EnsureOverlay(JNIEnv* env) {
    if (g_inputReady && g_overlay && g_syncOverlay && g_isOverlayActive) return true;
    if (!env || !LoadOverlayClass(env)) return false;
    if (env->PushLocalFrame(16) != JNI_OK) return false;

    jobject instance = env->CallStaticObjectMethod(g_overlayClass, g_createOverlay);
    if (ClearJniFailure(env, "create overlay instance")) {
        env->PopLocalFrame(nullptr);
        return false;
    }
    if (!instance) {
        // Application initialization may not be complete yet. A later bounded
        // sync retry will call create() again without touching game state.
        env->PopLocalFrame(nullptr);
        return false;
    }

    jmethodID sync = env->GetMethodID(
        g_overlayClass, "sync", "(IIIIIIIZ)V");
    if (!sync || ClearJniFailure(env, "find overlay sync method")) {
        env->PopLocalFrame(nullptr);
        return false;
    }
    jmethodID isActive = env->GetMethodID(
        g_overlayClass, "isTouchActive", "()Z");
    if (!isActive || ClearJniFailure(env, "find overlay readiness method")) {
        env->PopLocalFrame(nullptr);
        return false;
    }
    g_overlay = env->NewGlobalRef(instance);
    g_syncOverlay = sync;
    g_isOverlayActive = isActive;
    env->PopLocalFrame(nullptr);
    if (!g_overlay) return false;

    g_inputReady = true;
    g_touchViewActive = false;
    SAFE_MENU_DIAG("Touch helper loaded; waiting for an attached Android touch view");
    return true;
}

bool EnsureOverlayWithRetry() {
    static std::chrono::steady_clock::time_point lastAttempt{};
    const auto now = std::chrono::steady_clock::now();
    if (g_inputReady) return true;
    if (lastAttempt.time_since_epoch().count() != 0 &&
        now - lastAttempt < std::chrono::seconds(2)) {
        return false;
    }
    lastAttempt = now;
    JNIEnv* env = AcquireMenuEnv();
    return env && EnsureOverlay(env);
}

jboolean SafeMenuNativeTouch(JNIEnv* env, jclass, jint source, jint action,
                             jfloat x, jfloat y, jlong eventTime) {
    (void)env;
    (void)eventTime;
    if ((source != SOURCE_BUTTON && source != SOURCE_PANEL) ||
        (action != ACTION_DOWN && action != ACTION_UP &&
         action != ACTION_MOVE && action != ACTION_CANCEL) ||
        !std::isfinite(x) || !std::isfinite(y) ||
        std::fabs(x) > 32768.0f || std::fabs(y) > 32768.0f) {
        return JNI_TRUE;
    }

    std::lock_guard<std::mutex> lock(g_eventMutex);
    if (g_events.size() >= MAX_PENDING_TOUCH_EVENTS) {
        if (action == ACTION_MOVE) return JNI_TRUE;
        // Preserve a safe final state on overflow. Coalescing arbitrary down/up
        // events could leave ImGui pressed forever, so reset before the latest.
        g_events.clear();
        g_resetInputOnDrain = true;
    }
    g_events.push_back(SafeTouchEvent{
        static_cast<int>(source), static_cast<int>(action),
        static_cast<float>(x), static_cast<float>(y)});
    return JNI_TRUE;
}

void ResetTouchState(SafeMenuState& state, ImGuiIO& io) {
    state.draggingButton = false;
    state.draggingPanel = false;
    state.buttonMoved = false;
    g_activeTouchSource = 0;
    io.MouseDown[0] = false;
}

void ProcessButtonEvent(const SafeTouchEvent& event, SafeMenuState& state,
                        ImGuiIO& io, int screenWidth, int screenHeight) {
    io.MouseDown[0] = false;
    if (event.action == ACTION_DOWN && !state.menuOpen && !g_activeTouchSource) {
        state.draggingButton = true;
        state.buttonMoved = false;
        state.buttonDownX = event.x;
        state.buttonDownY = event.y;
        state.buttonOriginX = state.buttonX;
        state.buttonOriginY = state.buttonY;
        g_activeTouchSource = SOURCE_BUTTON;
        return;
    }
    if (!state.draggingButton || g_activeTouchSource != SOURCE_BUTTON) return;

    if (event.action == ACTION_MOVE) {
        const float dx = event.x - state.buttonDownX;
        const float dy = event.y - state.buttonDownY;
        const float dragThreshold = 12.0f * state.uiScale;
        if (dx * dx + dy * dy > dragThreshold * dragThreshold) state.buttonMoved = true;
        if (state.buttonMoved) {
            state.buttonX = state.buttonOriginX + dx;
            state.buttonY = state.buttonOriginY + dy;
            ClampLayout(state, screenWidth, screenHeight);
        }
        return;
    }
    if (event.action == ACTION_UP || event.action == ACTION_CANCEL) {
        if (event.action == ACTION_UP && !state.buttonMoved && !state.menuOpen) {
            state.menuOpen = true;
            state.draggingPanel = false;
        }
        state.draggingButton = false;
        state.buttonMoved = false;
        g_activeTouchSource = 0;
        if (!PACKAGE_NAME.empty()) menu::SaveMenuState(state, PACKAGE_NAME);
    }
}

void ProcessPanelEvent(const SafeTouchEvent& event, SafeMenuState& state,
                       ImGuiIO& io, int screenWidth, int screenHeight) {
    io.MousePos = ImVec2(event.x, event.y);
    if (event.action == ACTION_DOWN) {
        g_activeTouchSource = SOURCE_PANEL;
        io.MouseDown[0] = state.menuOpen;
        if (!state.menuOpen) return;
        const float localX = event.x - state.panelX;
        const float localY = event.y - state.panelY;
        const float titleHeight = 64.0f * state.uiScale;
        const float closeWidth = 96.0f * state.uiScale;
        if (localY >= 0.0f && localY <= titleHeight &&
            localX >= 0.0f && localX < state.panelWidth - closeWidth) {
            state.draggingPanel = true;
            state.panelDragOffsetX = localX;
            state.panelDragOffsetY = localY;
        }
        return;
    }
    if (g_activeTouchSource != SOURCE_PANEL) return;

    if (event.action == ACTION_MOVE) {
        io.MouseDown[0] = state.menuOpen;
        if (state.draggingPanel && state.menuOpen) {
            state.panelX = event.x - state.panelDragOffsetX;
            state.panelY = event.y - state.panelDragOffsetY;
            ClampLayout(state, screenWidth, screenHeight);
        }
        return;
    }
    if (event.action == ACTION_UP || event.action == ACTION_CANCEL) {
        io.MouseDown[0] = false;
        state.draggingPanel = false;
        g_activeTouchSource = 0;
        if (!PACKAGE_NAME.empty()) menu::SaveMenuState(state, PACKAGE_NAME);
    }
}

} // namespace

float SafeMenuScale(int screenWidth, int screenHeight) {
    const float shortest = static_cast<float>(
        std::max(1, std::min(screenWidth, screenHeight)));
    // ImGui's bundled font is raster-sized. Fixed 1.20x scaling is too small on
    // high-resolution tablets; scale both glyphs and targets to the EGL surface.
    return ClampFloat(shortest / 720.0f, 1.50f, 2.50f);
}

void SafeMenuResetLayout(SafeMenuState& state, int screenWidth, int screenHeight) {
    const float width = static_cast<float>(std::max(screenWidth, 1));
    const float height = static_cast<float>(std::max(screenHeight, 1));
    state.uiScale = SafeMenuScale(screenWidth, screenHeight);
    state.buttonSize = ClampFloat(std::min(width, height) * 0.075f, 88.0f, 152.0f);
    state.buttonX = 16.0f * state.uiScale;
    state.buttonY = std::min(80.0f * state.uiScale,
        std::max(0.0f, height - state.buttonSize - 16.0f * state.uiScale));
    state.panelWidth = std::max(1.0f, std::min(1120.0f, width - 32.0f * state.uiScale));
    state.panelHeight = std::max(1.0f, std::min(1000.0f, height - 32.0f * state.uiScale));
    state.panelX = (width - state.panelWidth) * 0.5f;
    state.panelY = (height - state.panelHeight) * 0.5f;
    state.draggingButton = false;
    state.draggingPanel = false;
    state.buttonMoved = false;
    state.menuExpanded = true;
    state.layoutScreenWidth = screenWidth;
    state.layoutScreenHeight = screenHeight;
    state.initializedLayout = true;
    ClampLayout(state, screenWidth, screenHeight);
}

void SafeMenuInputInitialize() {
    EnsureOverlayWithRetry();
}

bool SafeMenuInputIsReady() {
    return g_inputReady && g_touchViewActive;
}

void SafeMenuProcessInput(SafeMenuState& state, ImGuiIO& io,
                          int screenWidth, int screenHeight) {
    if (!state.initializedLayout ||
        state.layoutScreenWidth != screenWidth || state.layoutScreenHeight != screenHeight) {
        SafeMenuResetLayout(state, screenWidth, screenHeight);
    }

    // Load the persisted layout exactly once, after the first reset so that
    // saved values take precedence over defaults but are still clamped to the
    // current screen size below.
    static bool g_persistence_loaded = false;
    if (!g_persistence_loaded && !PACKAGE_NAME.empty()) {
        g_persistence_loaded = true;
        if (menu::LoadMenuState(state, PACKAGE_NAME)) {
            SAFE_MENU_DIAG("Persisted menu layout loaded");
        }
    }

    ClampLayout(state, screenWidth, screenHeight);

    std::deque<SafeTouchEvent> pending;
    bool reset = false;
    {
        std::lock_guard<std::mutex> lock(g_eventMutex);
        pending.swap(g_events);
        reset = g_resetInputOnDrain;
        g_resetInputOnDrain = false;
    }
    if (reset || (!state.menuOpen && g_activeTouchSource == SOURCE_PANEL)) {
        ResetTouchState(state, io);
    }

    for (const SafeTouchEvent& event : pending) {
        if (event.source == SOURCE_BUTTON) {
            ProcessButtonEvent(event, state, io, screenWidth, screenHeight);
        } else if (event.source == SOURCE_PANEL) {
            ProcessPanelEvent(event, state, io, screenWidth, screenHeight);
        }
    }
    ClampLayout(state, screenWidth, screenHeight);
}

void SafeMenuSyncOverlay(const SafeMenuState& state,
                         int screenWidth, int screenHeight) {
    struct SyncSignature {
        int buttonX;
        int buttonY;
        int buttonSize;
        int panelX;
        int panelY;
        int panelWidth;
        int panelHeight;
        bool menuOpen;
        bool operator==(const SyncSignature&) const = default;
    };
    const SyncSignature signature{
        static_cast<int>(std::lround(state.buttonX)),
        static_cast<int>(std::lround(state.buttonY)),
        static_cast<int>(std::lround(state.buttonSize)),
        static_cast<int>(std::lround(state.panelX)),
        static_cast<int>(std::lround(state.panelY)),
        static_cast<int>(std::lround(state.panelWidth)),
        static_cast<int>(std::lround(state.panelHeight)),
        state.menuOpen
    };
    static SyncSignature lastSignature{};
    static bool hasLastSignature = false;
    static auto lastSync = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    const bool changed = !hasLastSignature || !(signature == lastSignature);
    if (!changed && now - lastSync < std::chrono::milliseconds(500)) return;
    lastSignature = signature;
    hasLastSignature = true;
    lastSync = now;

    if (!EnsureOverlayWithRetry()) {
        if (!g_inputReady) g_touchViewActive = false;
        return;
    }
    JNIEnv* env = AcquireMenuEnv();
    if (!env) {
        g_inputReady = false;
        g_touchViewActive = false;
        return;
    }
    env->CallVoidMethod(
        g_overlay, g_syncOverlay,
        signature.buttonX, signature.buttonY, signature.buttonSize,
        signature.panelX, signature.panelY,
        signature.panelWidth, signature.panelHeight, signature.menuOpen);
    if (ClearJniFailure(env, "synchronize overlay geometry")) {
        if (g_overlay) env->DeleteGlobalRef(g_overlay);
        g_overlay = nullptr;
        g_inputReady = false;
        g_touchViewActive = false;
        return;
    }

    const jboolean active = env->CallBooleanMethod(g_overlay, g_isOverlayActive);
    if (ClearJniFailure(env, "read attached touch-view state")) {
        g_touchViewActive = false;
        return;
    }
    const bool wasActive = g_touchViewActive;
    g_touchViewActive = active == JNI_TRUE;
    if (wasActive != g_touchViewActive) {
        SAFE_MENU_DIAG("Android touch view active=%d", g_touchViewActive);
    }
}
