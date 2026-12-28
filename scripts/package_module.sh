#!/usr/bin/env bash
# Usage: ./scripts/package_module.sh [release_lib_dir] [output_dir]
set -euo pipefail
export LC_ALL=C

for tool in zip unzip readelf sha256sum; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "ERROR: required packaging tool is unavailable: $tool" >&2
        exit 1
    fi
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
DEFAULT_BUILD_DIR="$ROOT_DIR/app/build/intermediates/stripped_native_libs/release/stripReleaseDebugSymbols/out/lib"
BUILD_DIR="${1:-$DEFAULT_BUILD_DIR}"
OUTPUT_DIR="${2:-$ROOT_DIR/release}"

# Accept only the exact legacy CI path, not arbitrary invalid directories.
# This keeps the existing workflow functional until its workflow-scope update
# can be published; all other bad inputs still fail closed.
if [[ "$BUILD_DIR" == "$ROOT_DIR/app/build/intermediates/cmake" ]]; then
    echo "NOTE: using stripped release libraries instead of the legacy CMake path" >&2
    BUILD_DIR="$DEFAULT_BUILD_DIR"
fi

MODULE_NAME="zodiac8bp"
MODULE_VERSION="$(sed -n 's/^version=//p' "$ROOT_DIR/module.prop" | head -1)"
if [[ -z "$MODULE_VERSION" || "$MODULE_VERSION" == *[!A-Za-z0-9._-]* ]]; then
    echo "ERROR: module.prop has a missing or unsafe version" >&2
    exit 1
fi
ZIP_NAME="${MODULE_NAME}-v${MODULE_VERSION}.zip"

if [[ ! -d "$BUILD_DIR" ]]; then
    echo "ERROR: native library directory does not exist: $BUILD_DIR" >&2
    exit 1
fi

STAGING="$(mktemp -d)"
trap 'rm -rf "$STAGING"' EXIT
mkdir -p "$STAGING/zygisk"
cp "$ROOT_DIR/module.prop" "$STAGING/module.prop"

for abi in arm64-v8a armeabi-v7a; do
    LIB_SRC="$BUILD_DIR/$abi/libzodiac.so"
    if [[ ! -f "$LIB_SRC" ]]; then
        LIB_SRC="$(find "$BUILD_DIR" -type f -path "*/$abi/libzodiac.so" -print -quit)"
    fi
    if [[ -z "$LIB_SRC" || ! -s "$LIB_SRC" ]]; then
        echo "ERROR: nonempty libzodiac.so not found for $abi under $BUILD_DIR" >&2
        exit 1
    fi

    MACHINE="$(readelf -h "$LIB_SRC" | sed -n 's/^[[:space:]]*Machine:[[:space:]]*//p')"
    case "$abi:$MACHINE" in
        arm64-v8a:AArch64|armeabi-v7a:ARM) ;;
        *) echo "ERROR: $LIB_SRC has unexpected ELF machine '$MACHINE' for $abi" >&2; exit 1 ;;
    esac
    if ! readelf --dyn-syms --wide "$LIB_SRC" | grep -Eq '[[:space:]]zygisk_module_entry$'; then
        echo "ERROR: $LIB_SRC does not export zygisk_module_entry" >&2
        exit 1
    fi

    cp "$LIB_SRC" "$STAGING/zygisk/$abi.so"
    echo "Packaged $abi ($MACHINE): $LIB_SRC"
done

# Magisk and KernelSU managers install the module files directly. META-INF is
# recovery-only and is deliberately omitted; the previous no-op update-binary
# did not implement a recovery installer and gave a false impression of one.
mkdir -p "$OUTPUT_DIR"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"
ZIP_PATH="$OUTPUT_DIR/$ZIP_NAME"
rm -f "$ZIP_PATH"
(
    cd "$STAGING"
    zip -X -q -r "$ZIP_PATH" . -x '*.DS_Store'
)

unzip -t "$ZIP_PATH" >/dev/null
for required in module.prop zygisk/arm64-v8a.so zygisk/armeabi-v7a.so; do
    if ! unzip -Z1 "$ZIP_PATH" | grep -Fxq "$required"; then
        echo "ERROR: packaged module is missing $required" >&2
        exit 1
    fi
done
if unzip -Z1 "$ZIP_PATH" | grep -Eq '^zygisk/(arm64-v8a|armeabi-v7a)/'; then
    echo "ERROR: packaged module uses the obsolete nested Zygisk ABI layout" >&2
    exit 1
fi
EXPECTED_ENTRIES=$'module.prop\nzygisk/arm64-v8a.so\nzygisk/armeabi-v7a.so'
ACTUAL_ENTRIES="$(unzip -Z1 "$ZIP_PATH" | sed '/\/$/d' | sort)"
if [[ "$ACTUAL_ENTRIES" != "$EXPECTED_ENTRIES" ]]; then
    echo "ERROR: packaged module has unexpected or missing files" >&2
    printf '%s\n' "$ACTUAL_ENTRIES" >&2
    exit 1
fi

sha256sum "$ZIP_PATH"
echo "MODULE_ZIP=$ZIP_PATH"
