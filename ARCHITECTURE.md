# Architecture — Zodiac 8 Ball Pool

## Overview

Zodiac 8 Ball Pool is a Magisk Zygisk module (`zodiac8bp`) that loads into the
target process `com.miniclip.eightballpool` and provides a staging, read-only
testing overlay plus companion APK support. The design separates **rendering
injection** (always available) from **legacy game-memory functionality** (disabled
until a validated version-specific profile exists).

```
                    Zygote (zygisk loads module here)
                         |
                    Target process starts
                         |
              preAppSpecialize (target detection)
                         |
              postAppSpecialize -> RuntimeWorker
                         |
              Find validated runtime game ELF (/proc/self/maps)
                         |
              InstallHooks -> xhook_register eglSwapBuffers PLT
                         |
              eglSwapBuffers called -> __IMGUI__() -> Dear ImGui overlay
                         |
              Floating button / panel (draggable, opacity, pass-through)
```

---

## Native library (`libzodiac.so`)

Built once per ABI with CMake + NDK. Exports only `zygisk_module_entry`
(the Zygisk entry point); all other symbols are hidden
(`CXX_VISIBILITY_PRESET hidden`, `-fvisibility=hidden`).

### Entry points

- `zygisk_module_entry(api_table, env)` — registered by `REGISTER_ZYGISK_MODULE`.
- `JNI_OnLoad(vm, reserved)` — companion APK JNI load.
- `Java_com_..._nativeStartRemotePanel` — starts remote-panel polling.
- `Java_com_..._onSendConfig(key, value)` — config map writes.
- `Java_com_..._getExpTime` — license expiry.
- `Java_com_..._MenuColor` — login state.

### Lifecycle

1. `onLoad(api, env)` — caches `JavaVM`, registers diagnostic components.
2. `preAppSpecialize(args)` — detects target package; disables module for
   non-targets (`DLCLOSE_MODULE_LIBRARY`).
3. `postAppSpecialize(args)` — starts `RuntimeWorker` (detached pthread).
4. `RuntimeWorker` — polls `/proc/self/maps` up to 120s for a validated runtime
   game ELF, then calls `InstallHooks`.
5. `InstallHooks` — xhook-registers `eglSwapBuffers` on the exact runtime ELF
   path, refreshes, verifies the original PLT entry is preserved.

---

## Rendering overlay

- One ImGui context bound to a single EGL context.
- `__IMGUI__()` runs inside the hooked `eglSwapBuffers`, guarded by a render
  mutex.
- `SetupImgui()` initializes ImGui + Android + OpenGL3 backends once.
- `DrawFloatingButton()` — small draggable "Z" button (tap opens menu).
- `DrawMenu()` — panel with status overlay, opacity slider, reset-position,
  inspection controls, genuine component diagnostics.
- Touch is handled by an independent embedded DEX overlay
  (`ZodiacMenuOverlay` via `InMemoryDexClassLoader`) that enqueues touch events;
  the render thread drains them. Pass-through outside the panel/button rect.
- Position persisted to `/data/data/<pkg>/files/zodiac_menu_state.json`.

---

## Memory safety

Reusable utilities in `include/zodiac/memory.h`:

- `is_mapped_range(address, length, prot)` — `/proc/self/maps` check.
- `read_checked_memory` / `mem_read_checked` — `process_vm_readv`-based reads,
  fail closed, no process-wide signal handler.
- `CheckedAddressAdd(base, offset, &result)` — overflow-safe address arithmetic.
- `IsAligned<T>(address)` — alignment check.
- `ReadBounded(address, requested, dst, max_length, &length_out)` — bounded
  read that never overruns a readable mapping.
- `edit_memory` / `set_protect` — mprotect-based temporary write with cache
  flush, restored to RX.

No hardcoded game offsets, object layouts, or memory references are used.

---

## Diagnostics

Thread-safe registry (`include/zodiac/diagnostic.{h,cpp}`). Each component
reports: name, compilation status, initialization status, runtime status, last
successful operation, last error, initialization duration, runtime health.

States: `NOT_COMPILED`, `NOT_INITIALIZED`, `WAITING`, `INITIALIZING`, `ACTIVE`,
`DEGRADED`, `FAILED`, `DISABLED`.

Components: `zygisk_module`, `render_hook`, `menu_input`, `staged_inspection`,
`remote_panel`, `native_logging`, `memory_safety`.

The floating menu renders a real **Component Diagnostics** table read live from
the registry (not inferred from file presence).

---

## Staged inspection (read-only, opt-in)

Compile-time gates (all OFF by default):

- `ZODIAC_ENABLE_INSPECTION_BASE` — checked revalidation of published runtime
  ELF header/base (reads ELF identity, ABI, program headers, dynamic segment).
- `ZODIAC_ENABLE_INSPECTION_GAME_MANAGER` — GameManager pointer readability only.
- `ZODIAC_ENABLE_INSPECTION_TABLE / BALLS / VISUAL_CUE` — fail closed (no
  validated 56.36.3 profile; read zero fields).

Every probe has a separate runtime menu checkbox defaulting OFF. Inspection is
incompatible with the legacy profile. No game object is ever interpreted.

---

## Companion APK (`com.zodiac.eightballpool.mod`)

- `MainActivity` — loads `libzodiac.so`, creates notification channel,
  shows floating control button (Telegram link), handles remote notifications.
- `fetchRemotePanelSettings(url)` — platform TLS HTTPS fetch used by the native
  remote-panel polling worker.
- `showRemoteNotification(id, title, body)` — one-shot notifications.
- `playUiSound(kind)` — best-effort UI feedback.

---

## Remote panel

Native polling worker (`mod/remote_panel.cpp`) fetches settings JSON over HTTPS
every 60s from the configured endpoint, parses with nlohmann/json, and exposes a
thread-safe snapshot (`QpRemotePanelSnapshot`) including app enabled/maintenance
state, version info, update URL, notices, and notifications. Notifications are
delivered once per user via `MainActivity.showRemoteNotification`.

---

## Key login (disabled by default)

`mod/keylogin.h` provides server license verification (login, auto-register,
periodic re-validation, expiry). It depends on `curl`+`openssl` prebuilt static
libs (ARM64 + ARMv7) and is only linked when the remote panel/keylogin path is
enabled. Default build keeps it compiled but inactive for the safe menu.

---

## CI/CD (GitHub Actions)

`.github/workflows/build.yml`:

- `unit-tests` — host C++ tests (26 cases).
- `native-build` — matrix: arm64-v8a × armeabi-v7a × Debug/Release/Diagnostic.
- `apk-build` — Gradle release APK.
- `package` — per-ABI + universal ZIPs + `build-report.txt`; fail-closed.
- `release` — GitHub Release on version tags (`v*`).

Artifacts: compiled `.so`, build info, APK, test results, Magisk ZIPs, report.
