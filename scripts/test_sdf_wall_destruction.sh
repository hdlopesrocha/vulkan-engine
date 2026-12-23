#!/usr/bin/env bash
# CPU contract test for the SDF rigid-body physics service, procedural brick
# wall SDF, Voronoi fracture, SDF collisions, sleeping and exact checkpoints.
# Usage: scripts/test_sdf_wall_destruction.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
OUT_DIR="${TMPDIR:-/tmp}/sdf_wall_destruction_test"
mkdir -p "$OUT_DIR"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/sdf_wall_destruction_test.cpp \
    src/geometry/physics/*.cpp \
    src/core/settings/SdfWallDestructionSettings.cpp \
    src/core/settings/SdfMasonryWallDestructionSettings.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    -o "$OUT_DIR/sdf_wall_destruction_test"
"$OUT_DIR/sdf_wall_destruction_test"
