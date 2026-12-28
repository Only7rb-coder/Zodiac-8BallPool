#!/usr/bin/env bash
# Print the canonical module version and version code from module.prop.
# module.prop is the single source of truth for Zodiac 8 Ball Pool versioning.
set -euo pipefail
export LC_ALL=C

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MODULE_PROP="$ROOT_DIR/module.prop"

if [[ ! -f "$MODULE_PROP" ]]; then
    echo "ERROR: module.prop not found at $MODULE_PROP" >&2
    exit 1
fi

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

echo "version=$MODULE_VERSION"
echo "version_code=$MODULE_VERSION_CODE"
