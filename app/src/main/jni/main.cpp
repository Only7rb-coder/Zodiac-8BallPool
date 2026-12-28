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
#include <elf.h>
#include <link.h>

#include "include/logger.h"
#include "include/includes.h"
#include "include/hook.h"
#include "include/java.h"
#include "include/input.h"
#include "include/pointers.h"
#include "zodiac/diagnostic.h"
#include "zodiac/safety.h"
#include "zodiac/synthetic_test.h"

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

#ifndef ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_DIAGNOSTIC_LOGGING 0
#endif
#if ZODIAC_DIAGNOSTIC_LOGGING
#define ZODIAC_DIAG(...) \
    __android_log_print(ANDROID_LOG_INFO, "ZodiacDiag", __VA_ARGS__)
#else
#define ZODIAC_DIAG(...) ((void)0)
#endif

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

// Centralized diagnostics (thread-safe). Component indices are captured once
// during onLoad and used throughout the module lifecycle.
static zodiac::DiagnosticRegistry& g_diag = zodiac::DiagnosticRegistry::Instance();
static std::size_t g_diag_zygisk = 0;
static std::size_t g_diag_render = 0;
static std::size_t g_diag_menu = 0;
static std::size_t g_diag_inspection = 0;
static std::size_t g_diag_remote = 0;
static std::size_t g_diag_logging = 0;
static std::size_t g_diag_memory = 0;
static std::atomic<bool> g_diag_registered{false};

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

struct RuntimeElfInfo {
    uintptr_t base = 0;
    size_t mappingSize = 0;
    std::string pathname;
};

static constexpr size_t MIN_RUNTIME_ELF_MAPPING = 1024 * 1024;
static constexpr size_t MAX_RUNTIME_ELF_PROGRAM_HEADERS = 128;
static constexpr size_t MAX_XHOOK_PATH_LENGTH = 400;

static bool IsExactGameDataPath(const std::string& path) {
    const std::string directPrefix =
        std::string("/data/data/") + TARGET_PACKAGE + "/";
    if (path.rfind(directPrefix, 0) == 0) return true;

    const auto matchesUserPrefix = [&path](const char* root) {
        const std::string prefix(root);
        if (path.rfind(prefix, 0) != 0) return false;

        size_t cursor = prefix.size();
        const size_t digitsBegin = cursor;
        while (cursor < path.size() && path[cursor] >= '0' && path[cursor] <= '9') {
            ++cursor;
        }
        if (cursor == digitsBegin) return false;

        const std::string packageSuffix = std::string("/") + TARGET_PACKAGE + "/";
        return cursor + packageSuffix.size() <= path.size() &&
               path.compare(cursor, packageSuffix.size(), packageSuffix) == 0;
    };
    return matchesUserPrefix("/data/user/") ||
           matchesUserPrefix("/data/user_de/");
}

static bool IsDeletedMappingPath(const std::string& path) {
    static constexpr char suffix[] = " (deleted)";
    const size_t suffixLength = sizeof(suffix) - 1;
    return path.size() >= suffixLength &&
           path.compare(path.size() - suffixLength, suffixLength, suffix) == 0;
}

static bool ValidateRuntimeElf(const RuntimeElfInfo& candidate) {
    if (!candidate.base || candidate.mappingSize < MIN_RUNTIME_ELF_MAPPING) return false;

    ElfW(Ehdr) header{};
    if (!read_checked_memory(candidate.base, &header, sizeof(header))) return false;
    if (std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
        header.e_ident[EI_DATA] != ELFDATA2LSB ||
        header.e_ident[EI_VERSION] != EV_CURRENT ||
        header.e_type != ET_DYN || header.e_version != EV_CURRENT ||
        header.e_ehsize != sizeof(ElfW(Ehdr))) {
        return false;
    }

#if defined(__aarch64__)
    if (header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_machine != EM_AARCH64) {
        return false;
    }
#elif defined(__arm__)
    if (header.e_ident[EI_CLASS] != ELFCLASS32 || header.e_machine != EM_ARM) {
        return false;
    }
#else
    return false;
#endif

    // xhook walks this table directly. Validate its complete readable range and
    // the two segment types its parser requires before permitting a refresh.
    if (header.e_phnum == 0 ||
        header.e_phnum > MAX_RUNTIME_ELF_PROGRAM_HEADERS ||
        header.e_phentsize != sizeof(ElfW(Phdr)) ||
        header.e_phoff < header.e_ehsize) {
        return false;
    }
    const uint64_t programTableSize =
        static_cast<uint64_t>(header.e_phnum) * sizeof(ElfW(Phdr));
    if (header.e_phoff > candidate.mappingSize ||
        programTableSize > candidate.mappingSize - header.e_phoff) {
        return false;
    }

    ElfW(Phdr) firstLoad{};
    ElfW(Phdr) dynamicSegment{};
    bool hasFirstLoad = false;
    bool hasDynamic = false;
    for (size_t index = 0; index < header.e_phnum; ++index) {
        uintptr_t address = 0;
        const uint64_t offset = static_cast<uint64_t>(header.e_phoff) +
                                index * sizeof(ElfW(Phdr));
        ElfW(Phdr) programHeader{};
        if (!CheckedAddressAdd(candidate.base, offset, &address) ||
            !read_checked_memory(address, &programHeader, sizeof(programHeader))) {
            return false;
        }
        if (!hasFirstLoad && programHeader.p_type == PT_LOAD &&
            programHeader.p_offset == 0) {
            firstLoad = programHeader;
            hasFirstLoad = true;
        }
        if (!hasDynamic && programHeader.p_type == PT_DYNAMIC) {
            dynamicSegment = programHeader;
            hasDynamic = true;
        }
    }
    if (!hasFirstLoad || !hasDynamic ||
        firstLoad.p_memsz < sizeof(ElfW(Ehdr)) ||
        candidate.base < firstLoad.p_vaddr ||
        dynamicSegment.p_memsz < sizeof(ElfW(Dyn)) ||
        dynamicSegment.p_memsz > 1024 * 1024 ||
        dynamicSegment.p_memsz % sizeof(ElfW(Dyn)) != 0) {
        return false;
    }

    const uintptr_t bias = candidate.base - firstLoad.p_vaddr;
    uintptr_t dynamicAddress = 0;
    if (!CheckedAddressAdd(bias, dynamicSegment.p_vaddr, &dynamicAddress) ||
        dynamicSegment.p_memsz > SIZE_MAX ||
        !is_mapped_range(dynamicAddress, static_cast<size_t>(dynamicSegment.p_memsz),
                         PROT_READ)) {
        return false;
    }

    // Require a terminator inside the validated dynamic segment so xhook cannot
    // walk beyond it while looking up symbols and relocation tables.
    const size_t dynamicCount =
        static_cast<size_t>(dynamicSegment.p_memsz) / sizeof(ElfW(Dyn));
    for (size_t index = 0; index < dynamicCount; ++index) {
        uintptr_t address = 0;
        ElfW(Dyn) entry{};
        if (!CheckedAddressAdd(dynamicAddress, index * sizeof(ElfW(Dyn)), &address) ||
            !read_checked_memory(address, &entry, sizeof(entry))) {
            return false;
        }
        if (entry.d_tag == DT_NULL) return true;
    }
    return false;
}

static bool FindRuntimeGameElf(RuntimeElfInfo* result) {
    if (!result) return false;
    *result = RuntimeElfInfo{};

    FILE* maps = std::fopen("/proc/self/maps", "r");
    if (!maps) return false;

    char line[2048];
    while (std::fgets(line, sizeof(line), maps)) {
        unsigned long long start = 0;
        unsigned long long end = 0;
        unsigned long long fileOffset = 0;
        char permissions[5] = {};
        char path[1024] = {};
        const int fields = std::sscanf(
            line, "%llx-%llx %4s %llx %*s %*s %1023[^\n]",
            &start, &end, permissions, &fileOffset, path);
        if (fields != 5 || fileOffset != 0 || start == 0 || end <= start ||
            start > UINTPTR_MAX || end > UINTPTR_MAX ||
            permissions[0] != 'r' || permissions[2] != 'x' ||
            permissions[3] != 'p') {
            continue;
        }

        const std::string pathname(path);
        const unsigned long long mappingSize = end - start;
        if (mappingSize < MIN_RUNTIME_ELF_MAPPING || mappingSize > SIZE_MAX ||
            pathname.empty() || pathname.size() > MAX_XHOOK_PATH_LENGTH ||
            !IsDeletedMappingPath(pathname) || !IsExactGameDataPath(pathname)) {
            continue;
        }

        RuntimeElfInfo candidate{
            static_cast<uintptr_t>(start), static_cast<size_t>(mappingSize), pathname};
        if (ValidateRuntimeElf(candidate) && candidate.mappingSize > result->mappingSize) {
            *result = candidate;
        }
    }
    std::fclose(maps);
    return result->base != 0;
}

// xhook uses POSIX basic regular expressions. Anchor and escape the complete
// maps pathname, including its literal " (deleted)" suffix, so no system ELF or
// second game ELF can match the rendering registration.
static std::string EscapeXhookPath(const std::string& pathname) {
    std::string escaped;
    escaped.reserve(pathname.size() * 2);
    for (const char value : pathname) {
        if (value == '.' || value == '[' || value == '\\' ||
            value == '*' || value == '^' || value == '$') {
            escaped.push_back('\\');
        }
        escaped.push_back(value);
    }
    return escaped;
}

DEFINES(int32_t, setActiveVisualCue, ptr arg1) {
    g_gameManagerInstance.store(arg1, std::memory_order_release);
    if (!_setActiveVisualCue) {
        g_gameManagerInstance.store(0, std::memory_order_release);
        return 0;
    }
    return _setActiveVisualCue(arg1);
}

static bool RegisterEglHook(const RuntimeElfInfo& runtimeElf) {
    const std::string exactPath = "^" + EscapeXhookPath(runtimeElf.pathname) + "$";
    const int registration = xhook_register(
        exactPath.c_str(), "eglSwapBuffers",
        reinterpret_cast<void*>(&Draw), reinterpret_cast<void**>(&_Draw));
    if (registration != 0) {
        ZODIAC_DIAG("RegisterEglHook: exact-path registration failed: %d", registration);
        return false;
    }
    ZODIAC_DIAG("RegisterEglHook: registered eglSwapBuffers for one runtime game ELF");
    return true;
}

static void InstallHooks(const RuntimeElfInfo& runtimeElf) {
    if (g_hooks_attempted.exchange(true)) return;
    ZODIAC_DIAG("InstallHooks: entered");

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    libmain = get8BPbase();
    if (!libmain) {
        g_hooks_attempted.store(false);
        ZODIAC_DIAG("InstallHooks: legacy libmain.so base unavailable");
        return;
    }
    LOGI("InstallHooks: libmain base resolved");
#else
    libmain = 0;
#endif

    // EGL and any explicitly enabled legacy input hooks share exactly one
    // registration/refresh lifecycle. Never patch the shared libEGL.so text.
    xhook_clear();
    xhook_enable_sigsegv_protection(0);
    xhook_enable_debug(ZODIAC_DIAGNOSTIC_LOGGING ? 1 : 0);
    _Draw = nullptr;
    g_renderHookReady.store(false);
    if (!RegisterEglHook(runtimeElf)) {
        xhook_clear();
        g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kFailed, false,
                          {}, "xhook_register eglSwapBuffers failed");
        ZODIAC_DIAG("InstallHooks: eglSwapBuffers registration failed");
        return;
    }
    g_diag.RecordSuccess(g_diag_render, "eglSwapBuffers xhook registered");

#if ZODIAC_ENABLE_LEGACY_GAME_CODE
    if (!__INPUT__()) LOGW("InstallHooks: legacy input hook registration failed");
#endif

    const int refreshResult = xhook_refresh(0);
    if (refreshResult != 0) {
        _Draw = nullptr;
        g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kFailed, false,
                          {}, "xhook_refresh failed");
        LOGW("InstallHooks: shared xhook refresh failed: %d", refreshResult);
        ZODIAC_DIAG("InstallHooks: shared xhook refresh failed: %d", refreshResult);
        return;
    }

    uintptr_t originalAddress = reinterpret_cast<uintptr_t>(_Draw);
#if defined(__arm__)
    originalAddress &= ~static_cast<uintptr_t>(1);
#endif
    if (!_Draw || _Draw == &Draw ||
        !is_mapped_range(originalAddress, sizeof(uint32_t), PROT_READ | PROT_EXEC)) {
        _Draw = nullptr;
        g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kFailed, false,
                          {}, "no valid eglSwapBuffers PLT original preserved");
        LOGW("InstallHooks: no valid eglSwapBuffers PLT original was preserved");
        ZODIAC_DIAG("InstallHooks: no compatible eglSwapBuffers relocation found");
        return;
    }

    g_renderHookReady.store(true);
    g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kActive, true,
                      "EGL PLT hook active; original preserved", {});
    LOGI("InstallHooks: runtime game ELF eglSwapBuffers PLT hook ready");
    ZODIAC_DIAG("InstallHooks: runtime game ELF eglSwapBuffers PLT hook ready");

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
    ZODIAC_DIAG("RuntimeWorker: started");
    g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kWaiting, false,
                      {}, "waiting for validated runtime game ELF");
    for (int attempt = 0; attempt < 120; ++attempt) {
        RuntimeElfInfo runtimeElf;
        if (FindRuntimeGameElf(&runtimeElf)) {
            // Publish only the already validated runtime identity for the
            // independent Stage B status/probe. This does not alter hooking.
            ZodiacInspectionPublishRuntimeElf(runtimeElf.base, runtimeElf.mappingSize);
#if ZODIAC_ENABLE_LEGACY_GAME_CODE
            if (!get8BPbase()) {
                sleep(1);
                continue;
            }
#endif
            ZODIAC_DIAG(
                "RuntimeWorker: validated runtime game ELF base=%p size=%llu path=%s",
                reinterpret_cast<void*>(runtimeElf.base),
                static_cast<unsigned long long>(runtimeElf.mappingSize),
                runtimeElf.pathname.c_str());
            g_diag.RecordSuccess(g_diag_render, "validated runtime game ELF discovered");
            InstallHooks(runtimeElf);
            return;
        }
        if ((attempt + 1) % 15 == 0) {
            ZODIAC_DIAG("RuntimeWorker: still waiting for a validated runtime game ELF");
        }
        sleep(1);
    }
    g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kFailed, false,
                      {}, "timed out waiting for validated runtime game ELF");
    LOGW("RuntimeWorker: timed out waiting for a validated runtime game ELF");
    ZODIAC_DIAG("RuntimeWorker: timed out waiting for a validated runtime game ELF");
}

class ZodiacModule : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override {
        api_ = api;
        env_ = env;
        if (env_ && env_->GetJavaVM(&g_VM) == JNI_OK) VM = g_VM;
        ZODIAC_DIAG("onLoad: api=%d env=%d", api_ != nullptr, env_ != nullptr);

        // Register every component exactly once. Compile-time gates decide
        // whether staged inspection is compiled in; everything else that
        // compiled into this translation unit is ACTIVE at compile time.
        if (!g_diag_registered.exchange(true)) {
            const auto initDur = std::chrono::steady_clock::duration{};

            g_diag_zygisk = g_diag.RegisterComponent(
                "zygisk_module", zodiac::DiagnosticState::kActive, ZODIAC_MODULE_VERSION);
            g_diag.SetInitialization(g_diag_zygisk, zodiac::DiagnosticState::kActive, initDur);
            g_diag.SetRuntime(g_diag_zygisk, zodiac::DiagnosticState::kActive, true,
                              "module onLoad completed", {});

            g_diag_render = g_diag.RegisterComponent(
                "render_hook", zodiac::DiagnosticState::kNotInitialized);
            // render_hook stays NOT_INITIALIZED until InstallHooks() succeeds
            // in RuntimeWorker (waits for validated runtime game ELF).

            g_diag_menu = g_diag.RegisterComponent(
                "menu_input", zodiac::DiagnosticState::kActive);
            // menu_input compilation state is kActive (it is compiled).
            // Initialization/runtime are set in SetupImgui() once ImGui +
            // the touch overlay are ready.

#if ZODIAC_ENABLE_INSPECTION_BASE
            g_diag_inspection = g_diag.RegisterComponent(
                "staged_inspection", zodiac::DiagnosticState::kActive);
#else
            g_diag_inspection = g_diag.RegisterComponent(
                "staged_inspection", zodiac::DiagnosticState::kNotCompiled);
#endif
            // staged_inspection reports kNotCompiled when the CMake flag is
            // OFF (default). This is an optional staged feature and does not
            // affect overall health.

            g_diag_remote = g_diag.RegisterComponent(
                "remote_panel", zodiac::DiagnosticState::kNotInitialized);
            // remote_panel runs in the companion process only; intentionally
            // NOT_INITIALIZED here.

            g_diag_logging = g_diag.RegisterComponent(
                "native_logging", zodiac::DiagnosticState::kActive);
            g_diag.SetInitialization(g_diag_logging, zodiac::DiagnosticState::kActive, initDur);
            g_diag.SetRuntime(g_diag_logging, zodiac::DiagnosticState::kActive, true,
                              "native logging available", {});

            g_diag_memory = g_diag.RegisterComponent(
                "memory_safety", zodiac::DiagnosticState::kActive);
            g_diag.SetInitialization(g_diag_memory, zodiac::DiagnosticState::kActive, initDur);
            g_diag.SetRuntime(g_diag_memory, zodiac::DiagnosticState::kActive, true,
                              "checked-read guards active", {});
        }
        g_diag.SetRuntime(g_diag_zygisk, zodiac::DiagnosticState::kActive, true,
                          "module onLoad completed", {});

        // Register synthetic billiards test fixture components. These use
        // synthetic data only — never the protected game's memory — and report
        // TEST_PASSED once their test suites pass.
        zodiac::RegisterSyntheticTestComponents();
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
        ZODIAC_DIAG(
            "preAppSpecialize: target=%d env=%d args=%d nice_name=%d cmdline_target=%d",
            isTarget, env_ != nullptr, args != nullptr,
            args && args->nice_name, IsTargetPackage());
        const auto targetState = isTarget
            ? zodiac::DiagnosticState::kActive
            : zodiac::DiagnosticState::kDisabled;
        g_diag.SetRuntime(g_diag_zygisk, targetState, isTarget,
                          isTarget ? "target process confirmed" : "non-target process", {});
        // render_hook stays kNotInitialized until InstallHooks() succeeds in
        // RuntimeWorker. On non-target it is intentionally never activated.
        if (isTarget) {
            g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kWaiting, false,
                              "awaiting render worker", {});
        } else {
            g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kDisabled, true,
                              "not a target process", {});
        }
        if (!isTarget && api_) api_->setOption(zygisk::DLCLOSE_MODULE_LIBRARY);
    }

    void postAppSpecialize(const zygisk::AppSpecializeArgs* args) override {
        (void)args;
        ZODIAC_DIAG(
            "postAppSpecialize: target=%d worker_already_started=%d",
            g_target_process.load(), g_worker_started.load());
        if (!g_target_process.load() || g_worker_started.exchange(true)) return;

        PACKAGE_NAME = TARGET_PACKAGE;
        LOGI("ZodiacModule: exact target process detected");
        g_diag.SetRuntime(g_diag_remote, zodiac::DiagnosticState::kDisabled, true,
                          "remote panel runs in companion process only", {});
        // Initialize and run synthetic billiards test fixtures; they report
        // TEST_PASSED / FAILED but never touch game memory.
        zodiac::InitializeSyntheticTestFixtures();
        if (!pthread(RuntimeWorker)) {
            g_worker_started.store(false);
            g_diag.SetRuntime(g_diag_render, zodiac::DiagnosticState::kFailed, false,
                              {}, "failed to start runtime worker thread");
            LOGW("ZodiacModule: failed to start runtime worker");
        }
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
