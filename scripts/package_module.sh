#!/usr/bin/env bash
# ============================================================================
# package_module.sh — Assemble the Magisk Zygisk module zip
#
# Usage: ./scripts/package_module.sh [build_dir] [output_dir]
#
# build_dir   — release native-library output directory
#               (default: app/build/intermediates/stripped_native_libs/release/
#                stripReleaseDebugSymbols/out/lib)
# output_dir  — directory for the output zip
#               (default: release/)
# ============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

DEFAULT_BUILD_DIR="$ROOT_DIR/app/build/intermediates/stripped_native_libs/release/stripReleaseDebugSymbols/out/lib"
BUILD_DIR="${1:-$DEFAULT_BUILD_DIR}"
OUTPUT_DIR="${2:-$ROOT_DIR/release}"

MODULE_NAME="zodiac8bp"
MODULE_VERSION="$(sed -n 's/^version=//p' "$ROOT_DIR/module.prop" | head -1)"
if [ -z "$MODULE_VERSION" ]; then
    echo "ERROR: module.prop does not contain a version" >&2
    exit 1
fi
ZIP_NAME="${MODULE_NAME}-v${MODULE_VERSION}.zip"

# Temporary staging directory
STAGING="$(mktemp -d)"
trap 'rm -rf "$STAGING"' EXIT

# ---------------------------------------------------------------
# 1. Copy module.prop
# ---------------------------------------------------------------
mkdir -p "$STAGING"
cp "$ROOT_DIR/module.prop" "$STAGING/module.prop"

# ---------------------------------------------------------------
# 2. Copy native libraries for each ABI
# ---------------------------------------------------------------
mkdir -p "$STAGING/zygisk"
for abi in arm64-v8a armeabi-v7a; do
    LIB_SRC="$BUILD_DIR/$abi/libzodiac.so"
    if [ ! -f "$LIB_SRC" ]; then
        LIB_SRC=$(find "$BUILD_DIR" -type f -path "*/$abi/libzodiac.so" -print -quit 2>/dev/null || true)
    fi
    # Retain compatibility with callers that still pass the obsolete cmake path.
    if [ -z "$LIB_SRC" ] || [ ! -s "$LIB_SRC" ]; then
        LIB_SRC="$DEFAULT_BUILD_DIR/$abi/libzodiac.so"
    fi
    if [ -z "$LIB_SRC" ] || [ ! -s "$LIB_SRC" ]; then
        echo "ERROR: nonempty libzodiac.so not found for $abi under $BUILD_DIR" >&2
        exit 1
    fi

    # Magisk expects the ABI name as the filename, not a nested ABI directory.
    cp "$LIB_SRC" "$STAGING/zygisk/$abi.so"
    echo "Packaged $abi: $LIB_SRC -> zygisk/$abi.so"
done

# ---------------------------------------------------------------
# 3. Create META-INF (minimal; Magisk ignores update-binary for zygisk-only)
# ---------------------------------------------------------------
mkdir -p "$STAGING/META-INF/com/google/android"
cat > "$STAGING/META-INF/com/google/android/update-binary" <<'EOF'
#!/sbin/sh
# Zygisk-only module — no update-binary needed.
echo "Zodiac 8 Ball Pool Zygisk module"
exit 0
EOF
chmod 755 "$STAGING/META-INF/com/google/android/update-binary"

# ---------------------------------------------------------------
# 4. Build the zip
# ---------------------------------------------------------------
mkdir -p "$OUTPUT_DIR"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"
ZIP_PATH="$OUTPUT_DIR/$ZIP_NAME"

cd "$STAGING"
zip -r "$ZIP_PATH" . -x '*.DS_Store' > /dev/null
cd "$ROOT_DIR"

unzip -t "$ZIP_PATH" > /dev/null
for abi in arm64-v8a armeabi-v7a; do
    if ! unzip -Z1 "$ZIP_PATH" | grep -Fxq "zygisk/$abi.so"; then
        echo "ERROR: packaged module is missing zygisk/$abi.so" >&2
        exit 1
    fi
done

echo ""
echo "============================================================"
echo "Verified Magisk module package created:"
echo "  $ZIP_PATH"
echo "============================================================"
