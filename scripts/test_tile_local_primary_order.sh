#!/usr/bin/env bash
# CPU contract test for Task M7 opt-in tile-local primary ordering plus static
# instrumentation-layout/source-contract checks. No Vulkan/GPU/app code runs.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${M7_TILE_LOCAL_TEST_LOG_DIR:-logs/morton-coherent-ray-batching/m7-gpu-tile-local-prototype/tests}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/tile_local_primary_order_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter \
    -I. -Ithird_party \
    tests/tile_local_primary_order_test.cpp \
    src/render/passes/octree/TileLocalPrimaryOrder.cpp \
    -o "$OUT"
{
    echo "# Task M7 tile-local CPU contract + static instrumentation checks"
    "$OUT"
    python3 - <<'PY'
from pathlib import Path

prelude = Path("shaders/includes/octree/RaymarchPrelude.glsl").read_text()
visibility = Path("shaders/includes/RayVisibility.glsl").read_text()
trace = Path("shaders/renderer/octree/OctreeRaymarchTrace.frag").read_text()
makefile = Path("Makefile").read_text()
renderer = Path("src/render/passes/octree/OctreeRaymarchRenderer.cpp").read_text()
vert = Path("shaders/renderer/octree/TileLocalTrace.vert").read_text()

def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")

require("const uint RM_COUNTER_RAYS = 100u;" in prelude,
        "RM_COUNTER_RAYS index 100 contract missing")
require("const uint RM_COUNTER_NODE_VISITS = 83u;" in prelude,
        "RM_COUNTER_NODE_VISITS index 83 contract missing")
require("const uint RM_COUNTER_FIELD_EVALS = 86u;" in prelude,
        "RM_COUNTER_FIELD_EVALS index 86 contract missing")
require("const uint RV_STAT_BUFFER_UINTS     = 128u;" in visibility,
        "128-word visibility+traversal stats buffer contract missing")
require("OCTREE_TRAVERSAL_STATS" not in trace,
        "production trace must not compile traversal counter atomics by default")
require("OctreeRaymarchTraceStatsFlat.frag.spv" in makefile and
        "-DOCTREE_TRAVERSAL_STATS=1" in makefile,
        "opt-in stats trace variant build rule missing")
require("VULKAN_TILE_LOCAL_PRIMARY" in renderer,
        "opt-in tile-local env switch missing from renderer")
require("OctreeRaymarchTraceStatsFlat.frag.spv" in renderer,
        "stats trace module path missing from renderer")
require("TileLocalTrace.vert.spv" in renderer,
        "tile-local vertex module path missing from renderer")
require("gl_InstanceIndex" in vert and "kPadBits = 7u" in vert and
        "kTileSize = 16u" in vert,
        "tile-local vertex shader contract missing")
print("tile_local_primary_static_contract: ok")
PY
} 2>&1 | tee "$LOG_DIR/test_tile_local_primary_order.log"
test "${PIPESTATUS[0]}" -eq 0
