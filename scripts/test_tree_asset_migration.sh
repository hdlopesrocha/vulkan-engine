#!/usr/bin/env bash
# CPU-only contract tests for the explicit .vktree v2 -> v3 semantic binding
# migration tool. Destructive fixtures run in an isolated temporary work root;
# production assets are only read by the read-only dry-run test.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/tree-asset-migration
LOG="${TREE_ASSET_MIGRATION_TEST_LOG:-logs/tree-asset-migration/tree-asset-migration-tests.log}"
: > "$LOG"
exec > >(tee "$LOG") 2>&1

source scripts/build_tree_asset_migration_common.sh
build_tree_asset_migration_common

BUILD_DIR="$TREE_ASSET_MIGRATION_BUILD_DIR"
TEST_OBJ="$BUILD_DIR/tree_asset_migration_test.o"
TEST_BIN="$BUILD_DIR/tree_asset_migration_test"
if [[ ! -f "$TEST_OBJ" || tests/tree_asset_migration_test.cpp -nt "$TEST_OBJ" ]]; then
    g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
        -I. -Ithird_party -c tests/tree_asset_migration_test.cpp -o "$TEST_OBJ"
fi
relink=0
if [[ ! -x "$TEST_BIN" || "$TEST_OBJ" -nt "$TEST_BIN" ]]; then
    relink=1
elif find "$BUILD_DIR/obj" -name '*.o' -newer "$TEST_BIN" -print -quit | grep -q .; then
    relink=1
fi
if [[ "$relink" == 1 ]]; then
    g++ -std=c++23 -O2 "$TEST_OBJ" $TREE_ASSET_MIGRATION_COMMON_OBJS \
        -Wl,--allow-multiple-definition -lstb -lz -lpthread -o "$TEST_BIN"
fi

echo "=== CLI contract checks ==="
failures=0
expect_exit() {
    local expected="$1"
    local label="$2"
    shift 2
    set +e
    local output
    output="$("$@" 2>&1)"
    local rc=$?
    set -e
    if [[ "$rc" -ne "$expected" ]]; then
        echo "FAIL CLI $label (expected exit $expected, got $rc): $output"
        failures=$((failures + 1))
    else
        echo "PASS CLI $label (exit $rc)"
    fi
}

expect_exit 0 "help" scripts/migrate_tree_asset_semantic_bindings.sh --help
expect_exit 2 "no arguments" scripts/migrate_tree_asset_semantic_bindings.sh
expect_exit 2 "missing action" scripts/migrate_tree_asset_semantic_bindings.sh --canonical
expect_exit 2 "missing selection" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run
expect_exit 2 "both actions" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --apply --canonical
expect_exit 2 "combined selections" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --canonical --all
expect_exit 2 "unknown option" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --canonical --bogus
expect_exit 2 "manifest with dry-run" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --all --manifest manifest.json
expect_exit 2 "missing root value" scripts/migrate_tree_asset_semantic_bindings.sh --apply --all --root
expect_exit 2 "missing manifest value" scripts/migrate_tree_asset_semantic_bindings.sh --apply --all --manifest
expect_exit 2 "duplicate action" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --dry-run --all
expect_exit 2 "duplicate selection" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --all --all
expect_exit 1 "nonexistent root" scripts/migrate_tree_asset_semantic_bindings.sh --dry-run --all --root /tmp/opencode/definitely-missing-tree-migration-root
if grep -q 'FAIL CLI' "$LOG"; then
    exit 1
fi

echo "=== C++ migration fixture tests ==="
WORK="${TMPDIR:-/tmp}/tree_asset_migration_test_work"
rm -rf "$WORK"
if ! "$TEST_BIN" "$PWD" "$WORK"; then
    echo "FAIL C++ migration test suite"
    exit 1
fi
rm -rf "$WORK"
echo "ALL TREE ASSET MIGRATION TESTS PASSED"
