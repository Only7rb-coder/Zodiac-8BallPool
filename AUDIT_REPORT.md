# Zodiac 8 Ball Pool — Full Code Audit & Improvement Report

**Repository:** https://github.com/Only7rb-coder/Zodiac-8BallPool
**Module ID:** zodiac8bp
**Target version:** 56.36.3 (module.prop: `version=2.0.3-56.36.3`, `versionCode=203`)
**Audit branch:** `audit/full-improve-test` (created from `develop/zodiac8bp-full-build`, legacy OFF)
**HEAD commit:** c835acd `fix: critical build breakers`
**Platform constraint:** Termux on aarch64 Android — Google NDK host tools (cmake/aapt2) are x86_64 only, so the **full Gradle/Android NDK build cannot run on-device** (see Finding #BUILD-02). Host syntax checks performed with host `clang++` + NDK sysroot headers instead.

---

## Phase 0 — Inventory

| Property | Value |
|----------|-------|
| HEAD commit | c835acd (audit/full-improve-test) |
| Branch | audit/full-improve-test |
| Total files (excl. .git) | 625 |
| JDK | openjdk 17.0.21.1 |
| CMake | 4.5.2 (host), NDK cmake 3.22.1 (x86_64 — unusable on aarch64) |
| Ninja | 1.13.2 |
| clang/clang++ | 21.1.8 (host, aarch64) |
| Android SDK | platform-35, build-tools-35.0.0, NDK 27.0.12077973 installed (x86_64 host tools) |

### File tree by category

**First-party code (audited line-by-line):**
- Entry/lifecycle: `app/src/main/jni/main.cpp` (JNI_OnLoad, pre/postAppSpecialize, zygisk_module_entry)
- Safe menu (testable path): `menu/main.cpp`, `menu/safe_input.cpp/.h`, `menu/staged_inspection.cpp/.h`, `menu/ZodiacMenuOverlay.java` (generated from `menu/ZodiacMenuOverlay.java` via `scripts/generate_menu_overlay_dex.sh`), `menu/draw.h`, `menu/icons.cpp/.h`
- Core headers: `include/zodiac/{diagnostic,globals,hooks,logger,memory,safety,staged_features,synthetic_test,types}.h`, `include/zodiac_feature_flags.h`, `include/{includes,hook,input,java,logger,obfuscation,pointers,stacktrace,syscall,obfuscation,ArabicFix}.h`
- App layer: `app/src/main/java/.../MainActivity.java`, `TelegramLogoBase64.java`, `AndroidManifest.xml`
- Mod/legacy surface (DORMANT — legacy OFF, do NOT activate): `mod/keylogin.h`, `mod/remote_panel.cpp/.h`, `mod/ButtonClicker.h`, `PowerSlider.h`, `RangeSelector.h`, `ca_bundle.h`, `game/*.h`, `game/inc/*.h` (incl. `AutoPlay*`, `HumanScan*`, `Prediction*`, `GameMaster*` — note `AutoPlay.impl.h` ~4251 lines, `HumanScan.impl.h` ~2367 lines, `Prediction.h` ~1234 lines)
- Build: `build.gradle`, `app/build.gradle`, `settings.gradle`, `gradle.properties`, `gradle/libs.versions.toml`, `gradle/wrapper/`, `app/proguard-rules.pro`, `module.prop`, `app/src/main/jni/CMakeLists.txt`, `scripts/package_module.sh`, `scripts/generate_menu_overlay_dex.sh`, `scripts/read_version.sh`

**Vendored / generated (provenance/bloat audit only, not line-by-line):**
- `include/external/`: imgui (+custom_theme), json.hpp (nlohmann), curl/openssl prebuilts (both ABIs), libzip, Substrate, xhook, And64InlineHook, dlfcn, Vector, oxorany, obfusheader/obfy
- Generated asset headers (committed, NOT regenerated in CI): `ui_icon_assets.h` (~3.3 MB), `pirate_png.h` (~664 KB), `icons/*.h`, `assets/cue_skins/**/*.h`, `mod/ca_bundle.h`

**CI / scripts / docs:**
- `.github/workflows/build.yml`, `scripts/package_module.sh`, `scripts/generate_menu_overlay_dex.sh`, `scripts/read_version.sh`
- `README.md`, `BUILDING.md`, `ARCHITECTURE.md`, `TROUBLESHOOTING.md`, `CHANGELOG.md`, `STAGED_TESTING.md`, `COMPONENT_STATUS.md`, `TROUBLESHOOTING.md`

---

## Phase 1 — Component Map

| File | Role | Called by | Status |
|------|------|-----------|--------|
| `main.cpp` | Zygisk entry point; lifecycle; diagnostic registry init; render-worker spawn | zygisk_module_entry | **ACTIVE** |
| `include/zodiac/diagnostic.{h,cpp}` | Thread-safe component diagnostic registry | main.cpp, menu/main.cpp, synthetic_test.cpp | **ACTIVE** |
| `menu/main.cpp` | ImGui render loop (__IMGUI__), DrawMenu, DrawFloatingButton, diagnostics table | main.cpp (__IMGUI__) | **ACTIVE** |
| `menu/safe_input.cpp/.h` | Independent Android touch overlay (InMemoryDexClassLoader), button/panel drag, persistence | menu/main.cpp | **ACTIVE** |
| `menu/staged_inspection.cpp/.h` | Read-only Stage B inspection probes (base/GM/table/balls/cue) | menu/main.cpp | **GATED** (OFF by default) |
| `menu/draw.h` | ImGui drawing helpers (gradients, neon, text) | menu/main.cpp | **ACTIVE** |
| `menu/icons.cpp/.h` | Embedded icon assets | menu/main.cpp | **ACTIVE** |
| `menu/persistence.cpp/.h` | Floating-interface position persistence (JSON in app files dir) | menu/safe_input.cpp | **ACTIVE** |
| `mod/remote_panel.cpp/.h` | HTTPS remote-panel polling (settings + notifications) | main.cpp | **ACTIVE** (no game memory) |
| `mod/keylogin.h` | Server license verification (login/auto-register/revalidate) | (legacy gate) | **DORMANT** (legacy OFF) |
| `game/*`, `game/inc/*` | Legacy game-object headers (offsets, AutoPlay, HumanScan, Prediction) | (legacy gate) | **DORMANT** (legacy OFF) — no validated 56.36.3 profile |
| `include/zodiac/synthetic_test.{h,cpp}` | Synthetic billiards math self-checks reported as TEST_PASSED diagnostics | main.cpp | **ACTIVE** (diagnostic self-check, no game memory) |
| `tests/synthetic/billiards_math.cpp` | Same math, compiled INTO production module (see FINDING-03) | synthetic_test.cpp | **ACTIVE** (but should not ship in module) |

**Stage C / Stage D (prediction, aim, AutoPlay, HumanScan, writes, hooks):** DISABLED — no validated object state, legacy OFF, gated closed.

---

## Phase 2 — Baseline Build

Attempted: `./gradlew :app:assembleRelease --no-daemon` (all inspection OFF, legacy OFF, diagnostic OFF).

**Result: NOT RUNNABLE on-device.**

| Step | Result | Detail |
|------|--------|--------|
| SDK/NDK install | OK | platform-35, build-tools-35.0.0, NDK 27.0.12077973, CMake 3.22.1 installed via sdkmanager |
| CMake configure | FAIL | `cmake: 1: Syntax error: ")" unexpected` — NDK `cmake`/`aapt2` host binaries are **x86_64** (`e_machine=0x3e`) but device is **aarch64**. Google serves x86_64 Linux NDK host tools; no aarch64 host variant exists. |
| AAPT2 resources | FAIL | `aapt2: 2: Syntax error: "(" unexpected` — same x86_64-on-aarch64 mismatch. |
| Gradle build | FAIL | Blocked by the two above. |

**Verdict:** Full Gradle/Android NDK build **cannot run** on this aarch64 Termux device. Marked NOT RUN (see Finding #BUILD-02). Host syntax checks were substituted (see Phase 5).

---

## Phase 3 — Full Code Check

Findings use format: **ID | Severity | File:line | Evidence | Impact | Fix applied (commit) / Recommendation**

### A. Native C++

| ID | Severity | File:line | Evidence | Impact | Fix applied / Recommendation |
|----|----------|-----------|----------|--------|------------------------------|
| NAT-01 | Critical | `app/src/main/jni/menu.h:25-26` | `#include "imgui/inc/8bp.h"` (line 25) uses `ImDrawList*` before `#include <imgui/imgui.h>` (line 26) defines it. `8bp.h:1: error: unknown type name 'ImDrawList'` confirmed by host syntax check. | Build fails for any TU including menu.h. | **FIXED** (c835acd): swapped include order so `imgui.h` precedes `8bp.h`. |
| NAT-02 | Critical | `app/src/main/jni/CMakeLists.txt:103-107` | Comment falsely claims root `imgui.cpp` is a complete unity TU including draw/tables/widgets/backends. Changelog in `src/imgui.cpp` (lines 420, 505, 613) confirms these were split into separate files. Backends exist but are not listed → undefined references to `ImGui_ImplAndroid_Init`, `ImGui_ImplOpenGL3_Init`, draw/table/widget symbols at link. | Native library fails to link. | **FIXED** (c835acd): added `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`, `backends/imgui_impl_android.cpp`, `backends/imgui_impl_opengl3.cpp`; excluded `custom_theme.cpp` (included by root imgui.cpp). |
| NAT-03 | High | `app/src/main/jni/CMakeLists.txt:99-100` | `zodiac/synthetic_test.cpp` and `tests/synthetic/billiards_math.cpp` compiled into the production `zodiac` shared library; `tests/synthetic` added to `include_directories`. Test scaffolding ships in the production Zygisk module. | Production module contains test scaffolding; `main.cpp` calls `RegisterSyntheticTestComponents()`/`InitializeSyntheticTestFixtures()`. | **Recommendation:** Move `billiards_math.cpp` out of `tests/` into `app/src/main/jni/zodiac/` (it is diagnostic math, not a test), or remove the synthetic diagnostic components + their `main.cpp` call sites. Requires build verification (blocked by #BUILD-02). |
| NAT-04 | Medium | `app/src/main/jni/menu.h:25` | `8bp.h` defines `DrawEightBallLoading(ImDrawList*)` with a function **body** in a header. If `menu.h` is included by multiple TUs → multiple-definition linker errors. | Potential link errors if menu.h usage expands. | **Recommendation:** Move `DrawEightBallLoading` body to a .cpp file or mark `inline`. |
| NAT-05 | Medium | `app/src/main/jni/include/zodiac/synthetic_test.cpp:3` | `#include "billiards_math.h"` relies on `tests/synthetic` being on the include path (only true in CMake build). Fragile include. | Build breakage if include path changes. | **Recommendation:** Use `#include "zodiac/billiards_math.h"` after moving the file out of `tests/`. |
| NAT-06 | Low | `app/src/main/jni/game/Table.h:10` | `// TODO: wtf???? 0x38????` on `mPockets` offset — unvalidated table offset guess. | Dormant (legacy OFF); no runtime impact. | **Recommendation:** Leave dormant until validated 56.36.3 profile exists (per STAGED_TESTING.md). Do not activate. |
| NAT-07 | Info | `app/src/main/jni/main.cpp:331-338` | `DEFINES(setActiveVisualCue,...)` wrapper only compiled under `ZODIAC_ENABLE_LEGACY_GAME_CODE`. | Dormant (legacy OFF). | **OK** — correctly gated. |

Host syntax check (host `clang++` + NDK sysroot, `-target aarch64-linux-android21`):
- `main.cpp` — CLEAN (only vendored imgui `memset` warnings)
- `menu/main.cpp` — CLEAN after NAT-01 fix (only vendored json.hpp/imgui warnings)
- `menu/safe_input.cpp` — CLEAN
- `menu/staged_inspection.cpp` — CLEAN
- `include/zodiac/diagnostic.cpp` — CLEAN
- `mod/remote_panel.cpp` — CLEAN
- `zodiac/synthetic_test.cpp` — include-path artifact only (CMake adds `tests/synthetic`)

### B. Java / Android

| ID | Severity | File:line | Evidence | Impact | Recommendation |
|----|----------|-----------|----------|--------|----------------|
| JAVA-01 | Low | `AndroidManifest.xml:12-13` | `android:exported="true"` on MainActivity with `android.intent.action.MAIN` / `LAUNCHER`. | Component exported; acceptable for a launcher activity but confirm intent. | Confirm exported is required; otherwise set `exported="false"`. |
| JAVA-02 | Info | `MainActivity.java:43` | `System.loadLibrary("zodiac")` wrapped in try/catch; failure logged, `nativeLoaded=false`. | Graceful degradation if .so missing. | **OK** — fail-closed. |
| JAVA-03 | Info | `MainActivity.java:203-318` | Floating button uses `TYPE_APPLICATION` (not `TYPE_APPLICATION_OVERLAY`), no `SYSTEM_ALERT_WINDOW` permission declared. | Overlay may not display on Android 10+ without overlay permission. | Consider adding `SYSTEM_ALERT_WINDOW` permission + overlay permission check. |

### C. Security & Privacy

| ID | Severity | File:line | Evidence | Impact | Recommendation |
|----|----------|-----------|----------|--------|----------------|
| SEC-01 | Low | `mod/keylogin.h:43-46` | Hardcoded third-party endpoints: `watanengine.x10.mx`, `eyad.vipx.space`. | Server endpoints visible in binary; third-party domains. | Document endpoints; consider config-based. |
| SEC-02 | Info | `mod/keylogin.h:241-242` | curl `CURLOPT_SSL_VERIFYPEER=1L`, `CURLOPT_SSL_VERIFYHOST=2L`, `CURLOPT_CAINFO` set. | TLS verification ON with custom CA bundle. | **OK** — good practice. |
| SEC-03 | Info | `mod/remote_panel.cpp:103` | `value.rfind("https://", 0) != 0` rejects non-HTTPS URLs. | Remote panel enforces HTTPS. | **OK** — fail-closed. |
| SEC-04 | Low | `.gitignore:54-56` (was) | `*.jks`/`*.keystore` commented out → signing material could be committed. | Accidental keystore commit exposes signing key. | **FIXED** (c835acd): uncommented. |
| SEC-05 | Info | `mod/remote_panel.cpp` | `safe_read_memory`/`mem_read_checked` used; no game-object reads in remote panel. | No game memory access from remote panel. | **OK** — fail-closed. |
| SEC-06 | Info | Whole repo | Secrets scan: no private keys, tokens, or passwords found in first-party code. Hardcoded endpoints are URLs, not secrets. | — | **OK** — no secrets committed. |

### D. Build System

| ID | Severity | File:line | Evidence | Impact | Fix applied / Recommendation |
|----|----------|-----------|----------|--------|------------------------------|
| BUILD-01 | Critical | `app/build.gradle:45-53` | CMake args forwarded from Gradle; `module.prop` is single source of truth for version/versionCode (good). | Version drift prevented. | **OK** — correct. |
| BUILD-02 | Critical | On-device environment | NDK host tools (cmake/aapt2) are x86_64; device is aarch64 → `Syntax error: "(" unexpected`. Full Gradle build cannot run. | Baseline build NOT RUNNABLE on-device. | **Documented.** Use x86_64 build host (CI) for full build; host syntax checks substituted here. |
| BUILD-03 | Medium | `CMakeLists.txt:80` | `tests/synthetic` on `include_directories` — production include path references test directory. | Fragile; couples production to test layout. | **Recommendation:** Remove from production include path (move billiards_math out of tests/). |
| BUILD-04 | Low | `CMakeLists.txt:143` | `list(APPEND ZODIAC_SRCS "")` — empty placeholder for curl. | Harmless but sloppy. | **Recommendation:** Remove empty placeholder. |
| BUILD-05 | Info | `gradle/wrapper/gradle-wrapper.properties` | AGP 8.5.2, Gradle 8.7, JDK 17 — matches STAGED_TESTING.md. | — | **OK** — correct. |

### E. CI (.github/workflows/build.yml)

| ID | Severity | Evidence | Impact | Recommendation |
|----|----------|----------|--------|----------------|
| CI-01 | Info | JDK 17, SDK 35, build-tools 35.0.0, NDK 27, CMake 3.22.1 pinned. | Matches STAGED_TESTING.md. | **OK** — correct pins. |
| CI-02 | Info | Legacy `ZODIAC_ENABLE_LEGACY_GAME_CODE` default OFF; inspection gates OFF. | Fail-closed by default. | **OK** — correct. |
| CI-03 | Info | build.yml present with build matrix (arm64-v8a × armeabi-v7a × Debug/Release/Diagnostic), unit tests, packaging, release-on-tag. | — | **OK** — present. |

### F. Dependencies & Licenses

| Dep | Version | License | Notes |
|-----|---------|---------|-------|
| Dear ImGui | ~1.85 (per changelog in src/imgui.cpp) | MIT | OK |
| nlohmann/json | 3.x | MIT | OK |
| cURL / OpenSSL prebuilts | unknown (prebuilt .a for both ABIs) | MIT / OpenSSL | **Age/EOL risk** — prebuilt binaries, source not in repo; verify provenance & license compliance. |
| libzip | unknown | BSD-like | OK |
| Substrate / xhook / And64InlineHook | unknown | various | Inline hooking — dormant (legacy OFF). |
| topjohnwu libsu (core/service) | 5.1.0 | ? | Root utility — check license. |
| Glide | 4.16.0 | Apache 2.0 | OK |
| Material / AppCompat / ConstraintLayout | 1.11.0 / 1.7.0 / 2.1.4 | Apache 2.0 | OK |

**No GPL contamination evident.** Prebuilt curl/OpenSSL .a files lack accompanying source — recommend obtaining source or documenting binary provenance for license compliance.

### G. Repo Hygiene

| ID | Severity | Evidence | Fix applied / Recommendation |
|----|----------|----------|------------------------------|
| HYG-01 | Medium | 6 `.rartemp*` files in `curl/openssl-*/lib/...` and `ssl/...` (stray temp files). | **Recommendation:** Delete `.rartemp*` files (unreferenced build temp artifacts). |
| HYG-02 | Medium | `game/Ruleset old.h` (stale duplicate of `Ruleset.h`, contains a space). | **Recommendation:** Remove after confirming unreferenced (grep build). |
| HYG-03 | Medium | `MenuManager.h` duplicated at `app/src/main/jni/game/MenuManager.h` and `app/src/main/jni/MenuManager.h`. | **Recommendation:** Keep one, remove the other after confirming which is referenced. |
| HYG-04 | Low | `ui_icon_assets.h` (~3.3 MB) and `pirate_png.h` (~664 KB) are committed generated asset headers. | **Recommendation:** Regenerate in CI via script instead of committing; or confirm they're generated outputs not hand-edited. |
| HYG-05 | Low | `*.jks`/`*.keystore` commented out in `.gitignore`. | **FIXED** (c835acd). |

### H. Performance (safe path)

No per-frame allocations observed in safe menu; `SafeMenuSyncOverlay` throttles to 500 ms; `ZodiacInspectionUpdate()` throttles to 750 ms; `SafeMenuProcessInput` clamps layout each frame (negligible). Logging volume low in release (LOG* compiled out under NDEBUG). No measurable issues in safe path.

---

## Phase 5 — Testing (PASS / FAIL / NOT RUN)

### Build tests (host syntax check substituted for full NDK build — see #BUILD-02)

| Test | Result | Detail |
|------|--------|--------|
| Host syntax: `main.cpp` | PASS | clang++ -fsyntax-only + NDK sysroot, clean |
| Host syntax: `menu/main.cpp` | PASS | after NAT-01 fix |
| Host syntax: `menu/safe_input.cpp` | PASS | clean |
| Host syntax: `menu/staged_inspection.cpp` | PASS | clean |
| Host syntax: `include/zodiac/diagnostic.cpp` | PASS | clean |
| Host syntax: `mod/remote_panel.cpp` | PASS | clean |
| CMakeLists missing-source fix (NAT-02) | NOT RUN | cannot run x86_64 cmake on aarch64; fix verified by code review (all 5 files exist) |
| `scripts/package_module.sh` | NOT RUN | requires built .so artifacts |
| `scripts/generate_menu_overlay_dex.sh` | NOT RUN | requires Android SDK build-tools (d8) — installed but x86_64? d8 is Java, should work; not executed |
| `shellcheck` scripts | NOT RUN | shellcheck not installed |
| clang-tidy / cppcheck | NOT RUN | not installed |

### Device tests (NOT RUN — no Magisk/KernelSU + ZygiskNext + target device testing performed in this session)

| Test | Result | Detail |
|------|--------|--------|
| Install module ZIP, cold start, floating button | NOT RUN | requires authorized device |
| All inspection OFF: drag/open/close/opacity/reset/passthrough | NOT RUN | requires device |
| Base probe ON: ELF read PASS + PLT readiness | NOT RUN | requires device |
| Background/resume + orientation × cold-start stability | NOT RUN | requires device |

**Note:** A PASS here validates only the menu/render/ELF path — NOT GameManager/Table/Ball/VisualCue/prediction/automation.

---

## Phase 6 — Deliverables

### 1. Fixes applied (on `audit/full-improve-test`, commit c835acd)
- NAT-01: menu.h include order (`imgui.h` before `8bp.h`)
- NAT-02: CMakeLists lists the 5 missing ImGui translation units
- SEC-04/HYG-05: `.gitignore` uncomments `*.jks`/`*.keystore`

### 2. Findings deliberately NOT fixed (build unverifiable on-device)
- NAT-03: test code compiled into production module (requires removing `main.cpp` call sites — cannot verify build)
- NAT-04: `DrawEightBallLoading` body in header
- NAT-05: fragile `billiards_math.h` include path
- HYG-01/HYG-02/HYG-03/HYG-04: stale/duplicate/temp/bloat files (recommend removal after grep-confirming unreferenced, then re-baseline build)

### 3. Single biggest remaining risk
**The full Android NDK build has not been executed on this aarch64 device** because Google ships x86_64-only NDK host tools. The two CRITICAL fixes (NAT-01, NAT-02) are verified by code review + host syntax check but **have not been proven by a successful compile/link**. They must be validated on an x86_64 build host (CI) before merge.

### 4. Build command (for x86_64 CI host)
```bash
export JAVA_HOME=<jdk-17> ANDROID_SDK_ROOT=<sdk> ANDROID_HOME=$ANDROID_SDK_ROOT
bash scripts/generate_menu_overlay_dex.sh   # only if ZodiacMenuOverlay.java changed
bash gradlew :app:assembleRelease --no-daemon \
  -PZODIAC_DIAGNOSTIC_LOGGING=OFF \
  -PZODIAC_ENABLE_LEGACY_GAME_CODE=OFF \
  -PZODIAC_ENABLE_INSPECTION_BASE=OFF \
  -PZODIAC_ENABLE_INSPECTION_GAME_MANAGER=OFF \
  -PZODIAC_ENABLE_INSPECTION_TABLE=OFF \
  -PZODIAC_ENABLE_INSPECTION_BALLS=OFF \
  -PZODIAC_ENABLE_INSPECTION_VISUAL_CUE=OFF
bash scripts/package_module.sh
```

### 5. Verification of packaged ZIP (to be run on CI host)
- `unzip -l` must show exactly: `module.prop`, `zygisk/`, `zygisk/arm64-v8a.so`, `zygisk/armeabi-v7a.so` (no nested `zygisk/<abi>/`)
- `unzip -t` integrity OK
- `readelf -h` per .so: `Class: ELF64/AArch64` and `ELF32/ARM` respectively
- `readelf --dyn-syms` exports `zygisk_module_entry`

---

**End of report.**
