# Zodiac 8 Ball Pool (zodiac8bp)

Magisk Zygisk module for `com.miniclip.eightballpool` — ARM64 (arm64-v8a) and ARMv7 (armeabi-v7a).

**Module ID:** `zodiac8bp`  
**Current version:** `2.0.3-56.36.3` (version code `203`)  
**Primary build infrastructure:** GitHub Actions

---

## What this is

Zodiac 8 Ball Pool is a companion Magisk Zygisk module that injects a staging/read-only
testing overlay into the 8 Ball Pool package. The module:

- Loads into the target process via Zygisk (Magisk) or KernelSU with ZygiskNext.
- Validates the runtime game ELF and installs a read-only EGL `eglSwapBuffers` PLT hook
  for rendering injection.
- Renders an independent floating menu (Dear ImGui) over the game — draggable,
  repositionable, opacity-controlled, with touch pass-through outside the panel.
- Exposes a **component diagnostic registry** that reports genuine compilation,
  initialization, and runtime status for every module component.
- Provides a read-only staged-inspection framework (base ELF probe) with every
  runtime switch defaulting OFF.
- Ships a companion APK (`com.zodiac.eightballpool.mod`) with a floating control
  button and remote-panel notification support.

**Safety-by-design:** Legacy game offsets, object layouts, input hooks, prediction,
AutoPlay, HumanScan, and memory writes are **disabled by default** and remain
unavailable until a version-specific (56.36.3) profile is independently validated.
No fabricated offsets or game-object reads are shipped.

---

## Supported architectures

| ABI | ELF class | Machine |
|-----|-----------|---------|
| arm64-v8a | ELF64 | AArch64 |
| armeabi-v7a | ELF32 | ARM |

Both are built in every CI run and packaged into per-ABI and universal ZIPs.

---

## Repository layout

```
.
├── .github/workflows/build.yml   # Primary CI/CD pipeline (GitHub Actions)
├── app/                          # Companion APK + native JNI sources
│   ├── build.gradle
│   ├── src/main/jni/CMakeLists.txt   # Native build (CMake + Ninja)
│   ├── src/main/jni/main.cpp         # Zygisk entry point + lifecycle
│   ├── src/main/jni/include/         # Public headers (zodiac/*, logger, hooks, ...)
│   ├── src/main/jni/menu/            # Floating menu + safe input + persistence
│   ├── src/main/jni/mod/             # Remote panel, key login, Zygisk API
│   └── src/main/AndroidManifest.xml
├── module.prop                   # Magisk module manifest (single source of version)
├── scripts/
│   ├── package_module.sh         # Assembles installable Magisk ZIP(s)
│   ├── read_version.sh           # Reads canonical version from module.prop
│   └── generate_menu_overlay_dex.sh
├── tests/native/                 # Host unit tests (C++, runs in CI)
│   ├── test_main.cpp
│   ├── test_memory.cpp           # Memory-safety utilities
│   ├── test_diagnostic.cpp       # Diagnostic registry
│   ├── test_vectors.cpp          # Math/vector types
│   └── test_packaging.cpp        # Version & packaging consistency
├── zygisk/README.md              # Module ZIP layout
├── STAGED_TESTING.md             # Staged testing scope & device procedure
├── BUILDING.md                   # Build instructions
├── ARCHITECTURE.md               # Architecture overview
├── TROUBLESHOOTING.md            # Known issues & remedies
└── CHANGELOG.md                  # Release history
```

---

## Version management

`module.prop` is the **single source of truth** for version information:

```
id=zodiac8bp
name=Zodiac 8 Ball Pool
version=2.0.3-56.36.3
versionCode=203
```

`app/build.gradle` reads `module.prop` and forwards both `version` and
`versionCode` to CMake, so native code, module.prop, and packaged artifacts can
never drift apart. CI reads the version from `module.prop` via
`scripts/read_version.sh`.

---

## Installation

1. Download the latest `zodiac8bp-v<version>-universal.zip` (or a per-ABI zip)
   from the GitHub Actions build artifacts or a GitHub Release.
2. Install the ZIP through **Magisk Manager** or **KernelSU** (with ZygiskNext
   enabled).
3. Reboot the device.
4. Launch `com.miniclip.eightballpool`.
5. Verify the floating Zodiac menu appears and diagnostics report `ACTIVE`.

> ⚠️ Runtime experiments involving the protected application must use an isolated
> test application or an authorized test environment. A successful CI build is
> **not** proof of game-object compatibility on a live device.

---

## Verification

Inspect a downloaded ZIP:

```bash
unzip -l zodiac8bp-v2.0.3-56.36.3-universal.zip
# Expected:
#   module.prop
#   zygisk/arm64-v8a.so
#   zygisk/armeabi-v7a.so

unzip -t zodiac8bp-v2.0.3-56.36.3-universal.zip   # ZIP integrity

# Confirm each .so exports the Zygisk entry point:
readelf --dyn-syms --wide zygisk/arm64-v8a.so | grep zygisk_module_entry
readelf --dyn-syms --wide zygisk/armeabi-v7a.so | grep zygisk_module_entry

# Confirm ELF architecture:
readelf -h zygisk/arm64-v8a.so | grep -E 'Class|Machine'
readelf -h zygisk/armeabi-v7a.so | grep -E 'Class|Machine'
```

Check CI diagnostics via `adb logcat`:

```bash
adb logcat -v threadtime ZodiacDiag:I ZodiacMenu:I ZodiacInspect:I '*:S'
```

---

## GitHub Actions (primary build system)

The workflow (`.github/workflows/build.yml`) runs on every push, pull request,
manual dispatch, and version tag:

1. **Native unit tests** (host, 26 cases) — must pass.
2. **Native build matrix** — arm64-v8a × armeabi-v7a × Debug/Release/Diagnostic,
   compiled with NDK 27 + CMake 3.22.1 + Ninja. Every library is validated
   (ELF architecture + `zygisk_module_entry` export).
3. **Companion APK** — Gradle release build.
4. **Package Magisk module** — per-ABI + universal ZIPs + `build-report.txt`;
   fail-closed (no archive if any validation fails).
5. **GitHub Release** — on version tags (`v*`), publishes tested ZIPs.

See `BUILDING.md` for exact commands and artifact locations.

---

## Diagnostic infrastructure

Every component exposes (thread-safe): compilation status, initialization
status, runtime status, last successful operation, last error, initialization
duration, and runtime health. The floating menu renders a genuine
**Component Diagnostics** table (not inferred from file presence).

States: `NOT_COMPILED`, `NOT_INITIALIZED`, `WAITING`, `INITIALIZING`, `ACTIVE`,
`DEGRADED`, `FAILED`, `DISABLED`.

---

## Known limitations

- Staged inspection probes (Table, Ball-list, VisualCue) fail closed: no
  validated 56.36.3 profile exists, so they read zero fields.
- Legacy game hooks, prediction, AutoPlay, HumanScan, and memory writes remain
  disabled until an independently validated version-specific profile is supplied.
- Physical-device menu interaction and base-probe validation still require
  device testing (see `STAGED_TESTING.md`).
- CI builds cannot substitute for runtime validation on an authorized device.

See `TROUBLESHOOTING.md` and `ARCHITECTURE.md` for details.
