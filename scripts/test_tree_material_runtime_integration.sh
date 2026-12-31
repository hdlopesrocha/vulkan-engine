#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/runtime_tree_test_common.sh
build_runtime_tree_test_common
BUILD_DIR="${TREE_ASSET_MIGRATION_BUILD_DIR}"
OBJ="$BUILD_DIR/tree_material_runtime_integration_test.o"
BIN="$BUILD_DIR/tree_material_runtime_integration_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
    -I. -Ithird_party -c tests/tree_material_runtime_integration_test.cpp -o "$OBJ"
g++ -std=c++23 -O2 "$OBJ" $TREE_RUNTIME_TEST_COMMON_OBJS \
    -Wl,--allow-multiple-definition -Wl,--gc-sections \
    -lstb -lz -lpthread -o "$BIN"
mkdir -p logs/botanical-tree-semantic-material-runtime-integration
"$BIN" | tee logs/botanical-tree-semantic-material-runtime-integration/tree-material-runtime-integration-test.log
