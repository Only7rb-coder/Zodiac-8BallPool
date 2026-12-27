# Zodiac staged menu/read-only testing

## Scope and validation boundary

This stage preserves the validated game-ELF PLT `eglSwapBuffers` rendering hook and adds an independent interactive Android touch menu. The staged testing build compiles only the checked runtime-ELF/base probe in addition to the menu. Every runtime inspection switch defaults to OFF.

The source and both ARM architectures have been compile-tested. Physical-device menu interaction and the base probe still require device validation; a successful build is not proof of game-object compatibility.

## Compile-time flags

All flags default to `OFF`. Pass them as Gradle project properties; Gradle forwards them to CMake for both ABIs.

| Gradle/CMake flag | Compiled capability | In the delivered testing build |
| --- | --- | --- |
| `ZODIAC_ENABLE_INSPECTION_BASE` | Checked read-only revalidation of the published runtime ELF header/base | `ON` |
| `ZODIAC_ENABLE_INSPECTION_GAME_MANAGER` | GameManager pointer readability only; no fields, class assumptions, or calls | `OFF` |
| `ZODIAC_ENABLE_INSPECTION_TABLE` | Independent Table gate; currently fails closed because no validated 56.36.3 profile exists | `OFF` |
| `ZODIAC_ENABLE_INSPECTION_BALLS` | Independent ball-list gate; currently fails closed because no validated 56.36.3 profile exists | `OFF` |
| `ZODIAC_ENABLE_INSPECTION_VISUAL_CUE` | Independent VisualCue gate; currently fails closed because no validated 56.36.3 profile exists | `OFF` |
| `ZODIAC_DIAGNOSTIC_LOGGING` | `ZodiacDiag`, `ZodiacMenu`, and `ZodiacInspect` diagnostics | `ON` |

The safe menu is baseline functionality, not a legacy feature flag. `ZODIAC_ENABLE_LEGACY_GAME_CODE` remains `OFF`. Do not define or activate it. The staged inspection header rejects any build that combines legacy code with staged inspection. Object gates also require the base gate at compile time.

Compile availability does not activate a probe. Each available probe has a separate menu checkbox whose initial value is OFF. Enable only one probe for a test.

## Currently testable

1. Floating-button tap to open and drag to reposition.
2. Menu title-bar drag, `X`, and `Close menu`.
3. Status visibility, opacity, and reset-position controls.
4. Touch passthrough outside the active floating-button/panel rectangle.
5. `Validated runtime ELF / base probe`, after explicitly enabling its checkbox:
   - Uses the base published only after the existing checked runtime-ELF discovery succeeds.
   - Checks address/size invariants and performs a checked ELF-header read.
   - Rechecks ELF identity, endianness, type, class, and ABI machine.
   - Reports PLT renderer readiness separately.
   - Reads no game object and calls no game function.

The other object rows are locked when not compiled. Even if individually compiled later, Table, ball-list, and VisualCue currently report a skipped state and read zero fields until a validated version-specific pointer/profile is supplied. GameManager can probe only pointer readability; a readable pointer is not layout validation.

## Deliberately disabled

- The complete legacy game profile and offset-zero `libmain.so` discovery assumption.
- Legacy `MCInput` native touch hooks and `setActiveVisualCue` inline hooking.
- Hard-coded global/object offsets and dormant legacy object layouts.
- Table fields, ball containers/elements, VisualCue fields, and class-name assumptions.
- Prediction, aim helpers, and all rendering derived from game-object state.
- AutoPlay, HumanScan, AutoQueue, input synthesis, native game-function calls, and memory writes.
- Authentication or remote-panel gating of the safe menu.

## Build

Prerequisites: JDK 17, Android SDK platform 35, build-tools 35.0.0, NDK 27.0.12077973, and CMake 3.22.1. Android/Gradle builds should run from a normal local filesystem such as `/tmp`, not a network/persistent mount that cannot package Android resources reliably.

From the repository root:

```bash
export JAVA_HOME=/path/to/jdk-17
export ANDROID_SDK_ROOT=/path/to/android-sdk
export ANDROID_HOME="$ANDROID_SDK_ROOT"
export PATH="$JAVA_HOME/bin:$PATH"

# Regenerate only after changing menu/ZodiacMenuOverlay.java.
bash scripts/generate_menu_overlay_dex.sh

bash gradlew :app:assembleRelease \
  -PZODIAC_DIAGNOSTIC_LOGGING=ON \
  -PZODIAC_ENABLE_INSPECTION_BASE=ON \
  --no-daemon

bash scripts/package_module.sh
```

Do not add `-PZODIAC_ENABLE_LEGACY_GAME_CODE=ON`. The other inspection properties may be omitted because they default to OFF.

For an additional compile-only check of the independent object gates, use a separate build directory and set the desired object flag together with `ZODIAC_ENABLE_INSPECTION_BASE=ON`. That does not make the object layout valid or authorize device testing with legacy offsets.

## Device test and logs

Install the distinct staged testing ZIP, force-stop the game, start it cold, and keep it in a menu before entering a match. First verify open/close/drag and passthrough with every inspection checkbox OFF. Then enable only the base checkbox and confirm that it reports a checked ELF read and PLT renderer readiness. Repeat with background/resume and orientation changes before any in-match test.

Collect diagnostics with:

```bash
adb logcat -v threadtime ZodiacDiag:I ZodiacMenu:I ZodiacInspect:I '*:S'
```

A visible menu or a PASS base probe validates only that menu/render/ELF path. It does not validate GameManager, Table, Ball, VisualCue, prediction, physics, or automation.

## Requirements before any later object read

1. An independently validated pointer-acquisition source for the exact protected 56.36.3 runtime; no stale global address and no assumption that the first ELF mapping contains object pointers.
2. A version-specific layout profile with evidence for every field/container offset and ABI-specific sizes.
3. Checked reads, overflow-safe address arithmetic, alignment and mapping checks, bounded container counts, finite/range validation for numeric values, and fail-closed skip logs.
4. One object family enabled at a time, with the menu/input path remaining functional when every object gate is off or rejected.
5. Repeated cold-start, background/resume, menu, and in-match stability captures before prediction. Automation and writes remain a separate later decision, not an automatic next step.
