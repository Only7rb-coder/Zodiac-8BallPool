#!/usr/bin/env bash
# scripts/package_module.sh — Assemble installable Magisk module ZIP(s) for Zodiac 8 Ball Pool.
#
# Usage:
#   scripts/package_module.sh [--abi arm64-v8a|armeabi-v7a|universal] \
#       [--build-dir DIR] [--output-dir DIR]
#
# Defaults: --abi universal, build-dir from the AGP stripped native libs output,
# output-dir=release/.
#
# Each ZIP contains exactly:
#   module.prop
#   zygisk/<abi>.so                       (one stripped .so per supported ABI)
#
# Fails closed: no archive is published if compilation output, ELF architecture,
# symbol export, or ZIP integrity validation fails.
set -euo pipefail
export LC_ALL=C

ABI="universal"
BUILD_DIR=""
OUTPUT_DIR=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --abi)
            ABI="$2"; shift 2 ;;
        --build-dir|-b)
            BUILD_DIR="$2"; shift 2 ;;
        --output-dir|-o)
            OUTPUT_DIR="$2"; shift 2 ;;
        -h|--help)
            sed -n '2,22p' "$0"; exit 0 ;;
        *)
            echo "ERROR: unknown argument: $1" >&2; exit 2 ;;
    esac
done

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEFAULT_BUILD_DIR="$ROOT_DIR/app/build/intermediates/stripped_native_libs/release/stripReleaseDebugSymbols/out/lib"
[[ -z "$BUILD_DIR" ]] && BUILD_DIR="$DEFAULT_BUILD_DIR"
[[ -z "$OUTPUT_DIR" ]] && OUTPUT_DIR="$ROOT_DIR/release"

MODULE_NAME="zodiac8bp"
MODULE_PROP="$ROOT_DIR/module.prop"
MODULE_VERSION="$(sed -n 's/^version=//p' "$MODULE_PROP" | head -1)"
MODULE_VERSION_CODE="$(sed -n 's/^versionCode=//p' "$MODULE_PROP" | head -1)"

if [[ -z "$MODULE_VERSION" || "$MODULE_VERSION" == *[!A-Za-z0-9._-]* ]]; then
    echo "ERROR: module.prop has a missing or unsafe version" >&2
    exit 1
fi
if [[ -z "$MODULE_VERSION_CODE" || "$MODULE_VERSION_CODE" == *[!0-9]* ]]; then
    echo "ERROR: module.prop has a missing or non-integer versionCode" >&2
    exit 1
fi

for tool in zip unzip readelf sha256sum; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "ERROR: required packaging tool is unavailable: $tool" >&2
        exit 1
    fi
done

case "$ABI" in
    arm64-v8a|armeabi-v7a) ABIS=("$ABI") ;;
    universal) ABIS=(arm64-v8a armeabi-v7a) ;;
    *)
        echo "ERROR: invalid --abi '$ABI' (expected arm64-v8a, armeabi-v7a, or universal)" >&2
        exit 2 ;;
esac

if [[ ! -d "$BUILD_DIR" ]]; then
    echo "ERROR: native library directory does not exist: $BUILD_DIR" >&2
    exit 1
fi

# ---------------------------------------------------------------------------
# Validate and stage every requested ABI.
# ---------------------------------------------------------------------------
declare -A LIB_SRC
declare -A MACHINE

for abi in "${ABIS[@]}"; do
    lib_src="$BUILD_DIR/$abi/libzodiac.so"
    if [[ ! -f "$lib_src" ]]; then
        lib_src="$(find "$BUILD_DIR" -type f -path "*/$abi/libzodiac.so" -print -quit)"
    fi
    if [[ -z "$lib_src" || ! -s "$lib_src" ]]; then
        echo "ERROR: nonempty libzodiac.so not found for $abi under $BUILD_DIR" >&2
        exit 1
    fi
    machine="$(readelf -h "$lib_src" | sed -n 's/^[[:space:]]*Machine:[[:space:]]*//p')"
    case "$abi:$machine" in
        arm64-v8a:AArch64) ;;
        armeabi-v7a:ARM)   ;;
        *)
            echo "ERROR: $lib_src has unexpected ELF machine '$machine' for $abi" >&2
            exit 1 ;;
    esac
    if ! readelf --dyn-syms --wide "$lib_src" | grep -Eq '[[:space:]]zygisk_module_entry$'; then
        echo "ERROR: $lib_src does not export zygisk_module_entry" >&2
        exit 1
    fi
    LIB_SRC["$abi"]="$lib_src"
    MACHINE["$abi"]="$machine"
done

# ---------------------------------------------------------------------------
# Build report.
# ---------------------------------------------------------------------------
mkdir -p "$OUTPUT_DIR"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"
REPORT_FILE="$OUTPUT_DIR/build-report.txt"

cat > "$REPORT_FILE" <<EOF
ZODIAC 8 BALL POOL — BUILD & PACKAGE REPORT
============================================
Module ID:       zodiac8bp
Version:         $MODULE_VERSION
Version code:    $MODULE_VERSION_CODE
Git SHA:         ${GITHUB_SHA:-local}
Run ID:          ${GITHUB_RUN_ID:-local}
Run attempt:     ${GITHUB_RUN_ATTEMPT:-local}
Timestamp UTC:   $(date -u +%Y-%m-%dT%H:%M:%SZ)
ABI(s):          ${ABIS[*]}
Build dir:       $BUILD_DIR
Output dir:      $OUTPUT_DIR

Per-architecture validation:
EOF

for abi in "${ABIS[@]}"; do
    echo "  $abi:" >> "$REPORT_FILE"
    echo "    library : ${LIB_SRC[$abi]}" >> "$REPORT_FILE"
    echo "    machine : ${MACHINE[$abi]}" >> "$REPORT_FILE"
    echo "    symbols : exports zygisk_module_entry" >> "$REPORT_FILE"
done

echo "" >> "$REPORT_FILE"
echo "Packages:" >> "$REPORT_FILE"

# ---------------------------------------------------------------------------
# Assemble ZIP(s).
# ---------------------------------------------------------------------------
STAGING="$(mktemp -d)"
trap 'rm -rf "$STAGING"' EXIT
mkdir -p "$STAGING/zygisk"
cp "$MODULE_PROP" "$STAGING/module.prop"

for abi in "${ABIS[@]}"; do
    cp "${LIB_SRC[$abi]}" "$STAGING/zygisk/$abi.so"
    echo "Packaged $abi (${MACHINE[$abi]}): ${LIB_SRC[$abi]}"
done

zip_base="zodiac8bp-v${MODULE_VERSION}"
PACKAGE_OK=true

make_zip() {
    local zip_name="$1"
    local zip_path="$OUTPUT_DIR/$zip_name"
    rm -f "$zip_path"
    (
        cd "$STAGING"
        zip -X -q -r "$zip_path" . -x '*.DS_Store'
    )
    # Integrity check.
    if ! unzip -t "$zip_path" >/dev/null 2>&1; then
        echo "ERROR: ZIP integrity check failed: $zip_path" >&2
        PACKAGE_OK=false
        return 1
    fi
    # Required entries.
    if ! unzip -Z1 "$zip_path" | grep -Fxq "module.prop"; then
        echo "ERROR: packaged module is missing module.prop" >&2
        PACKAGE_OK=false
        return 1
    fi
    for abi in "${ABIS[@]}"; do
        if ! unzip -Z1 "$zip_path" | grep -Fxq "zygisk/$abi.so"; then
            echo "ERROR: packaged module is missing zygisk/$abi.so" >&2
            PACKAGE_OK=false
            return 1
        fi
    done
    # Reject the obsolete nested Zygisk layout.
    if unzip -Z1 "$zip_path" | grep -Eq '^zygisk/(arm64-v8a|armeabi-v7a)/'; then
        echo "ERROR: packaged module uses the obsolete nested Zygisk ABI layout" >&2
        PACKAGE_OK=false
        return 1
    fi
    # Exact entry set: module.prop + one zygisk/<abi>.so per ABI, nothing else.
    local actual expected=""
    actual="$(unzip -Z1 "$zip_path" | sed '/\/$/d' | LC_ALL=C sort)"
    expected="module.prop"
    for abi in "${ABIS[@]}"; do
        expected+=$'\n'"zygisk/$abi.so"
    done
    if [[ "$actual" != "$expected" ]]; then
        echo "ERROR: packaged module has unexpected files in $zip_path" >&2
        printf '%s\n' "$actual" >&2
        PACKAGE_OK=false
        return 1
    fi
    echo "  $zip_name -> $(sha256sum "$zip_path" | awk '{print $1}')" >> "$REPORT_FILE"
    echo "VALIDATED $zip_path"
    return 0
}

if [[ "$ABI" == "universal" ]]; then
    make_zip "${zip_base}-universal.zip"
else
    # Single-ABI zip: stage only that ABI's library.
    rm -f "$STAGING/zygisk"/*.so
    cp "${LIB_SRC[$ABI]}" "$STAGING/zygisk/$ABI.so"
    make_zip "${zip_base}-${ABI}.zip"
fi

if ! $PACKAGE_OK; then
    echo "ERROR: packaging failed; no valid archive published" >&2
    exit 1
fi

echo "Result: SUCCESS" >> "$REPORT_FILE"
echo "All requested packages validated and published to $OUTPUT_DIR"
