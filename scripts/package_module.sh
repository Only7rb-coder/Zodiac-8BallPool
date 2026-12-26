#!/usr/bin/env bash
# ============================================================================
# package_module.sh — Assemble the Magisk Zygisk module zip
#
# Usage: ./scripts/package_module.sh [build_dir] [output_dir]
#
# build_dir   — directory containing the built libzodiac.so files
#               (default: app/build/intermediates/cmake)
# output_dir  — directory for the output zip
#               (default: release/)
# ============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

BUILD_DIR="${1:-$ROOT_DIR/app/build/intermediates/cmake}"
OUTPUT_DIR="${2:-$ROOT_DIR/release}"

MODULE_NAME="zodiac8bp"
MODULE_VERSION="2.0.0"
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
for abi in arm64-v8a armeabi-v7a; do
    LIB_SRC="$BUILD_DIR/$abi/Release/libzodiac8bp.so"
    # CMake multi-config may place artifacts differently; try common paths
    if [ ! -f "$LIB_SRC" ]; then
        LIB_SRC=$(find "$BUILD_DIR" -path "*$abi*" -name "libzodiac.so" 2>/dev/null | head -1 || true)
    fi
    if [ -f "$LIB_SRC" ]; then
        mkdir -p "$STAGING/zygisk/$abi"
        cp "$LIB_SRC" "$STAGING/zygisk/$abi/libzodiac.so"
        echo "Packaged $abi: $LIB_SRC"
    else
        echo "WARNING: libzodiac.so not found for $abi (skipped)"
    fi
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
ZIP_PATH="$OUTPUT_DIR/$ZIP_NAME"

cd "$STAGING"
zip -r "$ZIP_PATH" . -x '*.DS_Store' > /dev/null
cd "$ROOT_DIR"

echo ""
echo "============================================================"
echo "Magisk module package created:"
echo "  $ZIP_PATH"
echo "============================================================"
