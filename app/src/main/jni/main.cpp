// ============================================================================
// main.cpp — Zodiac 8 Ball Pool Zygisk module entry point
//
// Loaded by Magisk / KernelSU Zygisk into every zygote-forked process.
// We only activate inside com.miniclip.eightballpool (8 Ball Pool).
// ============================================================================

#include "zygisk.hpp"
#include <jni.h>
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>
#include <string>
#include <atomic>
#include <cstring>

#include "include/logger.h"
#include "include/includes.h"
#include "include/hook.h"
#include "include/java.h"
#include "include/input.h"
#include "include/pointers.h"

#include "mod/remote_panel.h"
#include "mod/keylogin.h"

#include "game.h"
#include "menu.h"

#include <EGL/egl.h>

// ---------------------------------------------------------------------------
// eglSwapBuffers hook (defined in menu/main.cpp, same TU)
// ---------------------------------------------------------------------------
typedef void (*EGLSwapBuffersFn)(EGLDisplay, EGLSurface);
static void Draw(EGLDisplay dpy, EGLSurface surface);
extern EGLSwapBuffersFn _Draw;

// Target package name — we only hook 8 Ball Pool.
static constexpr char TARGET_PACKAGE[] = "com.miniclip.eightballpool";

static JavaVM* g_VM = nullptr;
JavaVM* VM = nullptr;  // defined here; declared extern in java.h / input.h
static bool g_target_process = false;
static std::atomic<bool> g_hooks_installed{false};

// Library base addresses (defined here, declared extern in zodiac/globals.h)
uintptr_t libmain = 0;
uintptr_t libanogs = 0;
uintptr_t libintl = 0;

std::string PACKAGE_NAME;
bool logged_in = false;

#if defined(__arm__)
// The bundled 32-bit OpenSSL archive uses the legacy GCC atomic builtin.
// NDK 27 exposes the equivalent __atomic builtin instead of this libgcc symbol.
extern "C" int zodiac_armv7_sync_add_and_fetch_4(volatile int* ptr, int value)
    __asm__("__sync_add_and_fetch_4");
extern "C" int zodiac_armv7_sync_add_and_fetch_4(volatile int* ptr, int value) {
    return __atomic_add_fetch(ptr, value, __ATOMIC_SEQ_CST);
}
#endif

std::atomic<long long> g_ExpiryTime{0};

// Screen dimensions and UI state (declared extern in zodiac/globals.h)
int Width = 0;
int Height = 0;
int Orientation = 0;
Point2D screenCenter{0, 0};
bool bOnInputEvent = false;
bool bImguiSetup = false;

// Scrambled offset vault
ScrambledVault g_Vault;

// ---------------------------------------------------------------------------
// Package-name detection
// ---------------------------------------------------------------------------
static bool IsTargetPackage(JNIEnv* env) {
    if (!env) return false;

    // Read the process name from /proc/self/cmdline — reliable, no JNI needed.
    std::string cmdline = getcmdline();
    if (cmdline.find(TARGET_PACKAGE) != std::string::npos) {
        return true;
    }

    // Fallback: check via ActivityThread currentApplication package name.
    jclass threadClass = env->FindClass("android/app/ActivityThread");
    if (!threadClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return false;
    }
    jmethodID currentApp = env->GetStaticMethodID(threadClass, "currentApplication", "()Landroid/app/Application;");
    if (!currentApp) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(threadClass);
        return false;
    }
    jobject app = env->CallStaticObjectMethod(threadClass, currentApp);
    if (env->ExceptionCheck() || !app) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(threadClass);
        return false;
    }
    jclass contextClass = env->FindClass("android/content/Context");
    jmethodID getPkg = env->GetMethodID(contextClass, "getPackageName", "()Ljava/lang/String;");
    jstring pkg = (jstring)env->CallObjectMethod(app, getPkg);
    bool isTarget = false;
    if (pkg) {
        const char* pkgChars = env->GetStringUTFChars(pkg, nullptr);
        if (pkgChars) {
            isTarget = (std::string(pkgChars) == TARGET_PACKAGE);
            env->ReleaseStringUTFChars(pkg, pkgChars);
        }
        env->DeleteLocalRef(pkg);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(contextClass);
    env->DeleteLocalRef(app);
    env->DeleteLocalRef(threadClass);
    return isTarget;
}

static uintptr_t get8BPbase() {
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        if (line.find("/libmain.so") == std::string::npos) continue;
        return static_cast<uintptr_t>(std::strtoull(line.c_str(), nullptr, 16));
    }
    return 0;
}

DEFINES(int32_t, setActiveVisualCue, ptr arg1) {
    sharedGameManager = arg1;
    return _setActiveVisualCue(arg1);
}

// ---------------------------------------------------------------------------
// Hook installation (runs once in the target process)
// ---------------------------------------------------------------------------
static void InstallHooks() {
    if (g_hooks_installed.exchange(true)) return;

    LOGI("InstallHooks: entering 8 Ball Pool process");

    // Resolve libmain base (8 Ball Pool's main shared library).
    libmain = get8BPbase();
    if (!libmain) {
        LOGW("InstallHooks: libmain base not yet resolved, hooks deferred");
        return;
    }
    LOGI("InstallHooks: libmain base = %p", (void*)libmain);

    // --- Hooks: game state and match lifecycle ---
    HOOK(libmain + 0x2d911e0, setActiveVisualCue);
    HOOK(libmain + 0x3068c94, StartMatch);

    // --- Hook: eglSwapBuffers (UI / ImGui render hook via xhook) ---
    xhook_clear();
    xhook_register(".*/libEGL\\.so$", "eglSwapBuffers", (void*)Draw, (void**)&_Draw);
    if (xhook_refresh(0) != 0) {
        LOGW("InstallHooks: xhook_refresh for eglSwapBuffers failed");
    } else {
        LOGI("InstallHooks: eglSwapBuffers hooked");
    }

    // --- Input hooking (ImGui touch pass-through) ---
    __INPUT__();

    // --- Crash / signal handlers ---
    setup_global_segv_handler();

    LOGI("InstallHooks: hooks installed successfully");

    // ========================================================================
    // OFFSET UPDATE GUIDE for 8 Ball Pool v56.36.3
    // ========================================================================
    // The offsets above (0x2d911e0, 0x3068c94, 0x4e9feb8, 0x4dde3e0, 0x4dfe838,
    // 0x4f06288, etc.) are from an older 8BP build. For v56.36.3 you MUST dump
    // fresh offsets from the target device's libmain.so:
    //
    //   1. Install 8BP v56.36.3 on a rooted device.
    //   2. Find libmain base:  cat /proc/<pid>/maps | grep libmain
    //   3. Find symbol offsets in IDA/Ghidra/objdump for:
    //        - setActiveVisualCue   (gives sharedGameManager)
    //        - StartMatch           (break / auto-queue)
    //        - sharedUserInfo       (0x4e9feb8 in old build)
    //        - sharedMainManager    (0x4dde3e0 in old build)
    //        - sharedMenuManager    (0x4dfe838 in old build)
    //        - sharedDirector       (0x4f06288 in old build)
    //   4. Update the hex values in main.cpp and menu/main.cpp.
    //   5. Rebuild: ./gradlew assembleDebug
    // ========================================================================
}

// ---------------------------------------------------------------------------
// ImGui initialization (deferred until libmain is available)
// ---------------------------------------------------------------------------
static void* ImGuiThread(void* arg) {
    (void)arg;
    // Wait for libmain to be ready before initializing ImGui (needs game state).
    while (!libmain) {
        sleep(1);
    }
    __IMGUI__();
    return nullptr;
}

// ---------------------------------------------------------------------------
// Zygisk Module implementation
// ---------------------------------------------------------------------------
class ZodiacModule : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override {
        // VM is already captured by JNI_OnLoad; do not overwrite it.
        (void)api;
        (void)env;
        LOGI("ZodiacModule::onLoad");
    }

    void preAppSpecialize(zygisk::AppSpecializeArgs* args) override {
        g_VM = nullptr;
        JNIEnv* env = nullptr;
        // We cannot safely get JNIEnv here reliably in preAppSpecialize;
        // package check is deferred to postAppSpecialize where the app is
        // partially specialized but still zygote-privileged.
        (void)args;
        LOGI("ZodiacModule::preAppSpecialize");
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs* args) override {
        JNIEnv* env = nullptr;
        JavaVM* vm = nullptr;
        // Retrieve the VM from the API table is not exposed directly;
        // we stash it via a companion or rely on JNI_OnLoad-like pattern.
        // Since Zygisk loads our .so via dlopen, JNI_OnLoad IS called
        // before onLoad. We capture VM there.

        if (!g_VM) {
            LOGW("ZodiacModule::postAppSpecialize: VM not yet captured");
            return;
        }

        jint getEnvResult = g_VM->GetEnv((void**)&env, JNI_VERSION_1_6);
        if (getEnvResult == JNI_EDETACHED) {
            if (g_VM->AttachCurrentThread(&env, nullptr) != 0) {
                LOGW("ZodiacModule::postAppSpecialize: failed to attach thread");
                return;
            }
        } else if (getEnvResult != JNI_OK) {
            LOGW("ZodiacModule::postAppSpecialize: failed to get JNIEnv");
            return;
        }

        // Read package name from the args (nice_name / se_info are not the
        // package name, so we fall back to /proc/self/cmdline + ActivityThread).
        g_target_process = IsTargetPackage(env);
        if (!g_target_process) {
            LOGI("ZodiacModule: not 8 Ball Pool (%s), skipping hooks",
                 getcmdline());
            if (getEnvResult == JNI_EDETACHED) g_VM->DetachCurrentThread();
            return;
        }

        LOGI("ZodiacModule: target process detected — %s", TARGET_PACKAGE);

        // Start remote panel polling (non-blocking, detached thread).
        QpRemotePanelStart();

        // Launch ImGui + hook installer on a detached thread.
        pthread_t thread;
        if (pthread_create(&thread, nullptr, ImGuiThread, nullptr) == 0) {
            pthread_detach(thread);
        }

        if (getEnvResult == JNI_EDETACHED) g_VM->DetachCurrentThread();
    }

    void preServerSpecialize(zygisk::ServerSpecializeArgs* args) override {
        (void)args;
        // Not needed for a game module.
    }

    void postServerSpecialize(const zygisk::ServerSpecializeArgs* args) override {
        (void)args;
        // Not needed for a game module.
    }
};

REGISTER_ZYGISK_MODULE(ZodiacModule)

// ---------------------------------------------------------------------------
// JNI_OnLoad — called when the .so is dlopen-ed by Zygisk.
// Captures the JavaVM pointer for later use.
// ---------------------------------------------------------------------------
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
    g_VM = vm;
    VM = vm;  // also set the global used by java.h / input.h
    LOGI("JNI_OnLoad: VM captured");
    return JNI_VERSION_1_6;
}

// ---------------------------------------------------------------------------
// JNI entry points used by the Java side (MainActivity) for remote panel.
// These remain available even though the module is Zygisk-loaded, because
// the .so is also packaged inside the debug/release APK for testing.
// ---------------------------------------------------------------------------
static void QpHandleSystemPanelAction(int action) {
    const QpRemotePanelSnapshot remote = QpGetRemotePanelSnapshot();
    if (action == 0) { // QP_SYSTEM_ACTION_REFRESH_STATUS
        QpRemotePanelRefreshNow();
        return;
    }
    if (action == 1) { // QP_SYSTEM_ACTION_REQUEST_UPDATE
        if (!remote.updateUrl.empty()) {
            // Open URL via JNI (best-effort, non-fatal).
            JNIEnv* env = GetJNIEnv();
            if (env) {
                jclass threadClass = env->FindClass("android/app/ActivityThread");
                if (threadClass) {
                    jmethodID currentApp = env->GetStaticMethodID(threadClass, "currentApplication", "()Landroid/app/Application;");
                    if (currentApp) {
                        jobject app = env->CallStaticObjectMethod(threadClass, currentApp);
                        if (app && !env->ExceptionCheck()) {
                            jclass uriClass = env->FindClass("android/net/Uri");
                            jclass intentClass = env->FindClass("android/content/Intent");
                            jclass contextClass = env->FindClass("android/content/Context");
                            if (uriClass && intentClass && contextClass) {
                                jmethodID parse = env->GetStaticMethodID(uriClass, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
                                jmethodID ctor = env->GetMethodID(intentClass, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V");
                                jmethodID addFlags = env->GetMethodID(intentClass, "addFlags", "(I)Landroid/content/Intent;");
                                jmethodID startActivity = env->GetMethodID(contextClass, "startActivity", "(Landroid/content/Intent;)V");
                                if (parse && ctor && addFlags && startActivity) {
                                    jstring urlValue = env->NewStringUTF(remote.updateUrl.c_str());
                                    jstring actionValue = env->NewStringUTF("android.intent.action.VIEW");
                                    jobject uri = env->CallStaticObjectMethod(uriClass, parse, urlValue);
                                    jobject intent = uri ? env->NewObject(intentClass, ctor, actionValue, uri) : nullptr;
                                    if (intent) {
                                        env->CallObjectMethod(intent, addFlags, 0x10000000);
                                        env->CallVoidMethod(app, startActivity, intent);
                                    }
                                    if (intent) env->DeleteLocalRef(intent);
                                    if (uri) env->DeleteLocalRef(uri);
                                    if (urlValue) env->DeleteLocalRef(urlValue);
                                    if (actionValue) env->DeleteLocalRef(actionValue);
                                }
                            }
                            env->DeleteLocalRef(contextClass);
                            env->DeleteLocalRef(intentClass);
                            env->DeleteLocalRef(uriClass);
                            env->DeleteLocalRef(app);
                        }
                        env->DeleteLocalRef(threadClass);
                    }
                }
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
        }
    }
}

// Expose the action handler to remote_panel.cpp
extern "C" void QpSetSystemPanelActionHandler(void (*handler)(int)) {
    (void)handler;
    // The handler is wired directly above via QpHandleSystemPanelAction.
}

extern "C" JNIEXPORT void JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_onSendConfig(
    JNIEnv* env, jobject /*thiz*/, jstring key, jstring value) {
    const char* k = env->GetStringUTFChars(key, nullptr);
    const char* v = env->GetStringUTFChars(value, nullptr);
    bool isOn = (v && v[0] == '1');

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

    if (k) env->ReleaseStringUTFChars(key, k);
    if (v) env->ReleaseStringUTFChars(value, v);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_getExpTime(
    JNIEnv* env, jobject /*thiz*/) {
    long long t = g_ExpiryTime.load();
    if (t == 0) return env->NewStringUTF("N/A");
    return env->NewStringUTF(std::to_string(t).c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_zodiac_eightballpool_mod_MainActivity_MenuColor(
    JNIEnv* /*env*/, jobject /*thiz*/) {
    return logged_in ? JNI_TRUE : JNI_FALSE;
}

// Include menu implementation in the same TU so it shares the static
// game globals (sharedGameManager, etc.) defined in the game headers.
#include "menu/main.cpp"
