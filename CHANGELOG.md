# Changelog — Zodiac 8 Ball Pool (zodiac8bp)

## [2.0.3-56.36.3] — Unreleased (develop branch)

### Added
- Centralized version management: `module.prop` is the single source of truth
  (`version=2.0.3-56.36.3`, `versionCode=203`); Gradle and CMake both read it
  so native code, module.prop, and artifacts never drift.
- Thread-safe diagnostic registry (`zodiac/diagnostic.{h,cpp}`): every component
  exposes compilation/init/runtime status, last operation, last error, init
  duration, and health. Rendered genuinely by the floating menu.
- Reusable memory-safety utilities (`zodiac/memory.h`): overflow-safe
  `CheckedAddressAdd`, `IsAligned<T>`, bounded `ReadBounded`,
  `process_vm_readv`-based `mem_read_checked`, fail-closed `edit_memory`.
- Floating-interface position persistence (`menu/persistence.{h,cpp}`): button
  and panel geometry saved to `/data/data/<pkg>/files/zodiac_menu_state.json`.
- Component diagnostics table in the floating menu (live registry data, not
  file inference).
- Host unit test infrastructure (`tests/native/`): memory safety, diagnostics,
  vectors, version/packaging consistency — 26 tests, all passing.
- GitHub Actions pipeline (`.github/workflows/build.yml`): matrix build
  (arm64-v8a × armeabi-v7a × Debug/Release/Diagnostic), host unit tests,
  native library validation (ELF arch + `zygisk_module_entry` export), APK
  build, per-ABI + universal Magisk ZIP packaging, `build-report.txt`, artifact
  publishing, and tagged releases.
- `scripts/package_module.sh`: fail-closed ZIP assembly with ELF architecture,
  symbol-export, ZIP-integrity, and exact-entry-set validation.
- `scripts/read_version.sh`: canonical version reader used by CI.
- Documentation: README.md, BUILDING.md, ARCHITECTURE.md, TROUBLESHOOTING.md,
  CHANGELOG.md.

### Changed
- CMakeLists now compiles only the root `imgui.cpp` unity TU (previously also
  listed its already-included draw/tables/widgets/backend files, causing
  duplicate-symbol link failures).
- `main.cpp` registers diagnostics in `onLoad`, `preAppSpecialize`,
  `postAppSpecialize`, `RuntimeWorker`, and `InstallHooks`.
- `menu/main.cpp` includes `menu/persistence.h` and calls `SaveMenuState` on
  layout reset.
- `safe_input.cpp` loads persisted layout once on first process-input drain and
  saves on touch-up/reset.
- `app/build.gradle` forwards `APP_VERSION_CODE` to CMake.
- GitHub Actions: SDK package spec corrected, configure diagnostics added,
  redundant `cp` removed, build-info paths aligned.

### Remained disabled (by design)
- Legacy game offsets, object layouts, input hooks (`MCInput`,
  `setActiveVisualCue`), prediction, AutoPlay, HumanScan, AutoQueue, and memory
  writes — unavailable until a validated 56.36.3 profile is supplied.
- Staged inspection object gates (Table, Ball-list, VisualCue) — fail closed;
  no validated profile exists.
- Key login / license validation — compiled but inactive for the safe menu.

## [2.0.1-56.36.3] — Previous (main branch)

Initial working state: Magisk Zygisk module skeleton, companion APK, safe menu,
EGL PLT hook, remote panel, key login. No GitHub Actions packaging pipeline,
no centralized diagnostics, no unit tests, version hardcoded in CI.
