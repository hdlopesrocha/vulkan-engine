#!/usr/bin/env bash
# Explicit CPU-only migration wrapper for committed .vktree assets
# (v2 -> v3 authoritative six-slot semantic material binding).
set -euo pipefail
cd "$(dirname "$0")/.."

source scripts/build_tree_asset_migration_common.sh
build_tree_asset_migration_common

OUT="${TMPDIR:-/tmp}/tree_asset_migration_tool"
BUILD_DIR="$TREE_ASSET_MIGRATION_BUILD_DIR"
TOOL_OBJ="$BUILD_DIR/tree_asset_migration_tool.o"
if [[ ! -f "$TOOL_OBJ" || tests/tree_asset_migration_tool.cpp -nt "$TOOL_OBJ" ]]; then
    g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
        -I. -Ithird_party -c tests/tree_asset_migration_tool.cpp -o "$TOOL_OBJ"
fi
relink=0
if [[ ! -x "$OUT" || "$TOOL_OBJ" -nt "$OUT" || ! -f "$BUILD_DIR/tool.linkstamp" ]]; then
    relink=1
elif find "$BUILD_DIR/obj" -name '*.o' -newer "$BUILD_DIR/tool.linkstamp" -print -quit | grep -q .; then
    relink=1
fi
if [[ "$relink" == 1 ]]; then
    g++ -std=c++23 -O2 "$TOOL_OBJ" $TREE_ASSET_MIGRATION_COMMON_OBJS \
        -Wl,--allow-multiple-definition -lstb -lz -lpthread -o "$OUT"
    touch "$BUILD_DIR/tool.linkstamp"
fi

"$OUT" "$@"
