// Zodiac 8 Ball Pool: Zygisk entry point and companion JNI entry points.
// Rendering injection is isolated from all legacy game-memory functionality.

#include "zygisk.hpp"
#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <string>
#include <atomic>
#include <cstring>
#include <cstdio>

#include "include/logger.h"
#include "include/includes.h"
#include "include/hook.h"
#include "include/java.h"
#include "include/input.h"
#include "include/pointers.h"
#include "zodiac/safety.h"

#include "mod/remote_panel.h"
#include "mod/keylogin.h"
#include "game.h"
#include "menu.h"

#include <EGL/egl.h>

typedef EGLBoolean (*EGLSwapBuffersFn)(EGLDisplay, EGLSurface);
EGLBoolean Draw(EGLDisplay dpy, EGLSurface surface);
extern EGLSwapBuffersFn _Draw;

static constexpr char TARGET_PACKAGE[] = "com.miniclip.eightballpool";
static constexpr char COMPANION_PACKAGE[] = "com.zodiac.eightballpool.mod";

static JavaVM* g_VM = nullptr;
JavaVM* VM = nullptr;
static std::atomic<bool> g_target_process{false};
static std::atomic<bool> g_worker_started{false};
static std::atomic<bool> g_hooks_attempted{false};

uintptr_t libmain = 0;
uintptr_t libanogs = 0;
uintptr_t libintl = 0;
std::string PACKAGE_NAME;
GameManager sharedGameManager;
std::atomic<uintptr_t> g_gameManagerInstance{0};
std::atomic<bool> g_renderHookReady{false};
bool logged_in = false;
std::atomic<long long> g_ExpiryTime{0};

#if defined(__arm__)
extern "C" int32_t zodiac_armv7_atomic_add_fetch_4(
    volatile int32_t* ptr, int32_t value) asm("__sync_add_and_fetch_4");
extern "C" int32_t zodiac_armv7_atomic_add_fetch_4(
    volatile int32_t* ptr, int32_t value) {
    return __atomic_add_fetch(ptr, value, __ATOMIC_SEQ_CST);
}
#endif

int Width = 0;
int Height = 0;
int Orientation = 0;
Point2D screenCenter{0, 0};
bool bOnInputEvent = false;
bool bImguiSetup = false;
ScrambledVault g_Vault;

static bool IsTargetPackage() {
    const char* processName = getcmdline();
    return processName && std::strcmp(processName, TARGET_PACKAGE) == 0;
}

static bool IsCompanionPackage() {
    const char* processName = getcmdline();
    return processName && std::strcmp(processName, COMPANION_PACKAGE) == 0;
}

// Resolve the ELF load base, not merely the first mapping whose pathname
// contains libmain.so. The file-offset-zero mapping identifies the load base.
static uintptr_t get8BPbase() {
    FILE* maps = std::fopen("/proc/self/maps", "r");
    if (!maps) return 0;

    uintptr_t base = 0;
    char line[1024];
    while (std::fgets(line, sizeof(line), maps)) {
        unsigned long long start = 0;
        unsigned long long end = 0;
        unsigned long long fileOffset = 0;
        char permissions[5] = {};
        char path[768] = {};
        const int fields = std::sscanf(
            line, "%llx-%llx %4s %llx %*s %*s %767[^\n]",
            &start, &end, permissions, &fileOffset, path);
        (void)end;
        if (fields != 5 || fileOffset != 0) continue;

        const char* basename = std::strrchr(path, '/');
        basename = basename ? basename + 1 : path;
        if (std::strcmp(basename, "libmain.so") != 0) continue;
        base = static_cast<uintptr_t>(start);
        break;
    }
    std::fclose(maps);
    return base;
}

DEFINES(int32_t, setActiveVisualCue, ptr arg1) {
    g_gameManagerInstance.store(arg1, std::memory_order_release);
    if (!_setActiveVisualCue) {
        g_gameManagerInstance.store(0, std::memory_order_release);
        return 0;
    }
    return _setActiveVisualCue(arg1);
}

static void InstallHooks() {
    if (g_hooks_attempted.exchange(true)) return;

    libmain = get8BPbase();
    if (!libmain) {
        g_hooks_attempted.store(false);
        return;
    }
    LOGI("InstallHooks: libmain base resolved");

    // xhook matches the ELF containing the call site. Restrict replacement to
    // the target app's own native libraries; matching libEGL.so itself does
    // not reliably intercept the game's eglSwapBuffers call sites.
    xhook_clear();
    xhook_enable_sigsegv_protection(0);
    _Draw = nullptr;
    const int eglRegistration = xhook_register(
        ".*/com\\.miniclip\\.eightballpool/.*", "eglSwapBuffers",
        reinterpret_cast<void*>(Draw), reinterpret_cast<void**>(&_Draw));

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    const bool inputRegistered = __INPUT__();
    if (!inputRegistered) LOGW("InstallHooks: legacy input hook registration failed");
#endif

    if (eglRegistration != 0) {
        LOGW("InstallHooks: eglSwapBuffers registration failed: %d", eglRegistration);
        return;
    }

    const int refreshResult = xhook_refresh(0);
    const bool renderReady = refreshResult == 0 && _Draw != nullptr;
    g_renderHookReady.store(renderReady);
    if (!renderReady) {
        LOGW("InstallHooks: eglSwapBuffers hook unavailable (refresh=%d)", refreshResult);
    } else {
        LOGI("InstallHooks: eglSwapBuffers hook ready");
    }

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    if (is_valid_libmain_offset(libmain, 0x2d911e0)) {
        const bool hooked = HOOK(reinterpret_cast<void*>(libmain + 0x2d911e0), setActiveVisualCue);
        if (!hooked || !_setActiveVisualCue) {
            LOGW("InstallHooks: setActiveVisualCue hook failed; automation remains unavailable");
        }
    } else {
        LOGW("InstallHooks: setActiveVisualCue address is not mapped executable memory");
    }
#else
    LOGW("InstallHooks: legacy game hooks, offsets, prediction, and automation are disabled");
#endif
}

static void RuntimeWorker() {
    // libmain is used as an app-native-load readiness marker for call-site
    // hooking. No stale game address is dereferenced in default safe mode.
    for (int attempt = 0; attempt < 120; ++attempt) {
        if (get8BPbase() != 0) {
            InstallHooks();
            return;
        }
        sleep(1);
    }
    LOGW("RuntimeWorker: timed out waiting for libmain.so");
}

class ZodiacModule : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override {
        api_ = api;
        env_ = env;
        if (env_ && env_->GetJavaVM(&g_VM) == JNI_OK) VM = g_VM;
    }

    void preAppSpecialize(zygisk::AppSpecializeArgs* args) override {
        bool isTarget = false;
        if (env_ && args && args->nice_name) {
            const char* niceName = env_->GetStringUTFChars(args->nice_name, nullptr);
            if (niceName) {
                isTarget = std::strcmp(niceName, TARGET_PACKAGE) == 0;
                env_->ReleaseStringUTFChars(args->nice_name, niceName);
            }
            if (env_->ExceptionCheck()) env_->ExceptionClear();
        } else if (!args || !args->nice_name) {
            // nice_name is required by the Zygisk API. This fallback covers
            // providers that omit it without ever using substring matching.
            isTarget = IsTargetPackage();
        }

        g_target_process.store(isTarget);
        if (!isTarget && api_) api_->setOption(zygisk::DLCLOSE_MODULE_LIBRARY);
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs* args) override {
        (void)args;
        if (!g_target_process.load() || g_worker_started.exchange(true)) return;

        PACKAGE_NAME = TARGET_PACKAGE;
        LOGI("ZodiacModule: exact target process detected");
        if (!pthread(RuntimeWorker)) g_worker_started.store(false);
    }

    void preServerSpecialize(zygisk::ServerSpecializeArgs* args) override {
        (void)args;
        if (api_) api_->setOption(zygisk::DLCLOSE_MODULE_LIBRARY);
    }

private:
    zygisk::Api* api_ = nullptr;
    JNIEnv* env_ = nullptr;
};

REGISTER_ZYGISK_MODULE(ZodiacModule)

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
    if (!vm) return JNI_ERR;
    g_VM = vm;
    VM = vm;
    if (IsCompanionPackage()) PACKAGE_NAME = COMPANION_PACKAGE;

    // Do not start networking here. System.loadLibrary runs during activity
    // initialization; MainActivity starts polling after its application
    // context and notification channel are ready.
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_nativeStartRemotePanel(
    JNIEnv* env, jobject thiz) {
    (void)env;
    (void)thiz;
    if (IsCompanionPackage()) QpRemotePanelStart();
}

extern "C" JNIEXPORT void JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_onSendConfig(
    JNIEnv* env, jobject thiz, jstring key, jstring value) {
    (void)thiz;
    if (!env || !key || !value) return;

    const char* k = env->GetStringUTFChars(key, nullptr);
    const char* v = env->GetStringUTFChars(value, nullptr);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        if (k) env->ReleaseStringUTFChars(key, k);
        if (v) env->ReleaseStringUTFChars(value, v);
        return;
    }

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    const bool isOn = (v && v[0] == '1');
    if (k) {
        if (std::strcmp(k, "ESP::LINES") == 0) {
            persistent_bool["bESP_DrawPredictionLine"] = isOn;
        } else if (std::strcmp(k, "ESP::POCKETS") == 0) {
            persistent_bool["bESP_DrawPockets"] = isOn;
        } else if (std::strcmp(k, "ESP::STATES") == 0) {
            persistent_bool["bESP_DrawPocketsShotState"] = isOn;
        } else if (std::strcmp(k, "AUTO::PLAY") == 0) {
            persistent_bool["bAutoPlay"] = isOn;
        } else if (std::strcmp(k, "AUTO::QUEUE") == 0) {
            persistent_bool["bAutoQueue"] = isOn;
        }
    }
#else
    // Companion-process map writes cannot control the separate game process.
    // Ignore them instead of implying that cross-process configuration works.
    (void)k;
    (void)v;
#endif

    if (k) env->ReleaseStringUTFChars(key, k);
    if (v) env->ReleaseStringUTFChars(value, v);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_getExpTime(
    JNIEnv* env, jobject thiz) {
    (void)thiz;
    if (!env) return nullptr;
    const long long time = g_ExpiryTime.load();
    return env->NewStringUTF(time == 0 ? "N/A" : std::to_string(time).c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_MenuColor(
    JNIEnv* env, jobject thiz) {
    (void)env;
    (void)thiz;
    return logged_in ? JNI_TRUE : JNI_FALSE;
}

#include "menu/main.cpp"
