# Troubleshooting — Zodiac 8 Ball Pool

---

## Build failures

### CMake configure fails

**Symptoms:** `Configure native build (CMake + Ninja)` step exits non-zero.

**Check:**
1. NDK and CMake versions are pinned (`NDK_VERSION=27.0.12077973`,
   `CMAKE_VERSION=3.22.1`).
2. `$ANDROID_NDK/build/cmake/android.toolchain.cmake` exists.
3. The source file list in `CMakeLists.txt` references only existing files.
   (CI now prints toolchain/version/file diagnostics on failure.)
4. `APP_VERSION` / `APP_VERSION_CODE` are forwarded from `module.prop`.

**Fix:** Inspect `$BUILD_ROOT/configure.log` (tail printed in the job summary
step) for the first error.

### Native link fails with duplicate symbols

**Symptom:** `ld.lld: error: duplicate symbol: ...`.

**Cause:** The root `imgui.cpp` is a unity translation unit that already
includes `src/imgui_draw.cpp`, `src/imgui_tables.cpp`, `src/imgui_widgets.cpp`,
and both backends. Listing them again duplicates symbols.

**Fix:** Compile only `${EXTERNAL_DIR}/imgui/imgui.cpp`. Do not list the
included backends separately.

### Package job fails: "are the same file"

**Symptom:** `cp: '.../libzodiac.so' and '.../libzodiac.so' are the same file`.

**Cause:** The package job copied each downloaded library onto itself
(`BUILD_DIR` already equaled the download directory).

**Fix:** Removed the redundant `cp` commands; `pkg-libs/<abi>/libzodiac.so`
is already the layout `scripts/package_module.sh` expects.

---

## ZIP / packaging validation

### `zygisk_module_entry` not exported

**Symptom:** Packaging reports `does not export zygisk_module_entry`.

**Cause:** The library was built with hidden visibility and the entry point is
not exported, or the wrong `.so` was staged.

**Fix:** Confirm `REGISTER_ZYGISK_MODULE(ZodiacModule)` is present in
`main.cpp` and that the release (stripped) library—not an intermediate—is
staged. `readelf --dyn-syms --wide libzodiac.so | grep zygisk_module_entry`
must return a GLOBAL DEFAULT symbol.

### Wrong ELF architecture

**Symptom:** `readelf -h` reports a machine that does not match the ABI.

**Cause:** Mixed ABI staging or wrong NDK target.

**Fix:** Build each ABI separately with `-DANDROID_ABI=<abi>` and stage into
the matching `zygisk/<abi>.so` slot. CI validates machine per ABI:
`arm64-v8a → AArch64`, `armeabi-v7a → ARM`.

### ZIP has unexpected entries

**Symptom:** `packaged module has unexpected files`.

**Cause:** Extra files (e.g. `META-INF`, nested `zygisk/<abi>/` directories)
were included.

**Fix:** The packager requires exactly `module.prop` + one `zygisk/<abi>.so`
per ABI. Recovery-only `META-INF` and the obsolete nested layout are rejected.

---

## Runtime

### Floating menu does not appear

**Symptom:** No "Z" button or panel in the target app.

**Check:**
1. Module installed via Magisk/KernelSU with Zygisk enabled.
2. Target package is exactly `com.miniclip.eightballpool`.
3. `adb logcat -v threadtime ZodiacDiag:I ZodiacMenu:I '*:S'` shows
   `onLoad`, `preAppSpecialize: target=1`, and render-worker progress.
4. The runtime game ELF was found (`RuntimeWorker: validated runtime game ELF`).

**Note:** A successful CI build is not proof of device compatibility. Physical
device testing is required (see `STAGED_TESTING.md`).

### Touch pass-through not working

**Symptom:** Taps outside the panel are swallowed.

**Check:** The embedded DEX overlay (`ZodiacMenuOverlay`) must load via
`InMemoryDexClassLoader` (Android 8+) and register `safeNativeTouch`.
Confirm `SafeMenuInputIsReady()` returns true via diagnostics.

### Diagnostic states stuck at NOT_INITIALIZED / FAILED

**Symptom:** A component reports `NOT_INITIALIZED` or `FAILED` in the menu.

**Check:** The corresponding `SetInitialization` / `SetRuntime` call was never
reached (e.g. `InstallHooks` timed out waiting for the runtime ELF). Inspect
`last_error` in the diagnostics table and `ZodiacDiag` logcat.

---

## Version mismatch

**Symptom:** `module.prop`, APK `versionName`, native `QP_LOCAL_APP_VERSION`,
and ZIP name disagree.

**Cause:** Version set in more than one place.

**Fix:** `module.prop` is the single source of truth. `app/build.gradle` and
CMake both read it; do not hardcode versions elsewhere. CI reads it via
`scripts/read_version.sh`.

---

## Getting help

Collect and share:

```bash
adb logcat -v threadtime ZodiacDiag:I ZodiacMenu:I ZodiacInspect:I '*:S' > zodiac_logcat.txt
unzip -l zodiac8bp-v<version>-universal.zip
cat build-report.txt   # from the failing CI run artifact
```
