# Building Zodiac 8 Ball Pool

Primary build infrastructure: **GitHub Actions** (`.github/workflows/build.yml`).
You do not need to compile locally, but the commands below work for local
verification.

---

## Prerequisites

| Tool | Version |
|------|---------|
| JDK | 17 (Temurin) |
| Android SDK | compileSdk 35, build-tools 35.0.0, platform-tools |
| Android NDK | 27.0.12077973 |
| CMake | 3.22.1 |
| Ninja | 1.13.x (bundled with NDK CMake) |

Set:

```bash
export JAVA_HOME=/path/to/jdk-17
export ANDROID_SDK_ROOT=/path/to/android-sdk
export ANDROID_HOME="$ANDROID_SDK_ROOT"
export PATH="$JAVA_HOME/bin:$ANDROID_HOME/cmdline-tools/latest/bin:$PATH"
export ANDROID_NDK=$ANDROID_HOME/ndk/27.0.12077973
```

Accept SDK licenses once:

```bash
yes | sdkmanager --licenses
sdkmanager "platforms;android-35" "build-tools;35.0.0" \
           "platform-tools" "ndk;27.0.12077973" "cmake;3.22.1"
```

---

## Version

`module.prop` is the single source of truth:

```bash
bash scripts/read_version.sh
# version=2.0.3-56.36.3
# version_code=203
```

---

## Local native build (one ABI)

```bash
BUILD_ROOT=/tmp/zodiac-cmake-build/arm64-v8a/release
mkdir -p "$BUILD_ROOT"

cmake -S app/src/main/jni -B "$BUILD_ROOT" \
  -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-35 \
  -DCMAKE_BUILD_TYPE=Release \
  -DAPP_VERSION="2.0.3-56.36.3" \
  -DAPP_VERSION_CODE=203 \
  -DZODIAC_DIAGNOSTIC_LOGGING=OFF \
  -DZODIAC_ENABLE_LEGACY_GAME_CODE=OFF

cmake --build "$BUILD_ROOT" --target zodiac -j"$(nproc)"
```

Output: `$BUILD_ROOT/libzodiac.so`

Validate:

```bash
readelf -h "$BUILD_ROOT/libzodiac.so" | grep -E 'Class|Machine'
readelf --dyn-syms --wide "$BUILD_ROOT/libzodiac.so" | grep zygisk_module_entry
```

---

## Local native build (both ABIs)

```bash
for abi in arm64-v8a armeabi-v7a; do
  BUILD_ROOT=/tmp/zodiac-cmake-build/$abi/release
  mkdir -p "$BUILD_ROOT"
  cmake -S app/src/main/jni -B "$BUILD_ROOT" \
    -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=$abi \
    -DANDROID_PLATFORM=android-35 \
    -DCMAKE_BUILD_TYPE=Release \
    -DAPP_VERSION="2.0.3-56.36.3" \
    -DAPP_VERSION_CODE=203 \
    -DZODIAC_DIAGNOSTIC_LOGGING=OFF \
    -DZODIAC_ENABLE_LEGACY_GAME_CODE=OFF
  cmake --build "$BUILD_ROOT" --target zodiac -j"$(nproc)"
done
```

---

## Companion APK (Gradle)

```bash
chmod +x gradlew
./gradlew assembleRelease
```

Output: `app/build/outputs/apk/release/*.apk`

---

## Host unit tests (no Android NDK required)

```bash
clang++ -std=c++20 -Wall -Wextra -Werror \
  -I app/src/main/jni/include \
  -I app/src/main/jni/include/external \
  -o /tmp/zodiac_tests \
  tests/native/test_main.cpp \
  tests/native/test_memory.cpp \
  tests/native/test_diagnostic.cpp \
  tests/native/test_vectors.cpp \
  tests/native/test_packaging.cpp \
  app/src/main/jni/include/zodiac/diagnostic.cpp

/tmp/zodiac_tests
```

Expected: all tests pass (currently 26/26).

---

## Package Magisk module

```bash
chmod +x scripts/package_module.sh

# Universal (both ABIs):
bash scripts/package_module.sh --abi universal \
  --build-dir /tmp/zodiac-cmake-build \
  --output-dir release

# Per-ABI:
bash scripts/package_module.sh --abi arm64-v8a \
  --build-dir /tmp/zodiac-cmake-build \
  --output-dir release
bash scripts/package_module.sh --abi armeabi-v7a \
  --build-dir /tmp/zodiac-cmake-build \
  --output-dir release
```

Produces `release/zodiac8bp-v2.0.3-56.36.3-universal.zip` (and per-ABI zips)
plus `release/build-report.txt`.

---

## GitHub Actions usage

The workflow runs automatically on:

- push to `main` / `develop/**`
- pull request to `main` / `develop/**`
- `workflow_dispatch` (manual) — optional `build_type` / `abi` inputs
- version tag `v*` → GitHub Release

No manual compilation is required. Artifacts are uploaded per run:

| Artifact name | Contents |
|---------------|----------|
| `libzodiac-<abi>-<build_type>` | Compiled `libzodiac.so` |
| `buildinfo-<abi>-<build_type>` | Build metadata (compiler, NDK, duration, arch) |
| `companion-apk-release` | Release APK |
| `test-results` | Host unit test output |
| `magisk-modules-<version>` | Per-ABI Magisk ZIPs |
| `magisk-module-universal-<version>` | Universal Magisk ZIP |
| `build-report-<version>` | Full build & package validation report |

On a version tag (`v*`), the `release` job publishes the tested ZIPs as a
GitHub Release. Diagnostic (non-tag) builds are distinguishable from release
builds.

---

## CMake options

| Option | Default | Meaning |
|--------|---------|---------|
| `ZODIAC_ENABLE_LEGACY_GAME_CODE` | OFF | Unverified legacy offsets/hooks/automation |
| `ZODIAC_DIAGNOSTIC_LOGGING` | OFF | Explicit Zygisk lifecycle diagnostics |
| `ZODIAC_ENABLE_INSPECTION_BASE` | OFF | Read-only runtime-ELF/base probe |
| `ZODIAC_ENABLE_INSPECTION_GAME_MANAGER` | OFF | GameManager pointer probe |
| `ZODIAC_ENABLE_INSPECTION_TABLE` | OFF | Table inspection gate |
| `ZODIAC_ENABLE_INSPECTION_BALLS` | OFF | Ball-list inspection gate |
| `ZODIAC_ENABLE_INSPECTION_VISUAL_CUE` | OFF | VisualCue inspection gate |

Inspection gates require `ZODIAC_ENABLE_INSPECTION_BASE=1` and are
incompatible with `ZODIAC_ENABLE_LEGACY_GAME_CODE=1`.
