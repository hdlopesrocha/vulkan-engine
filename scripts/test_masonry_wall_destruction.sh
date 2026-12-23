#!/usr/bin/env bash
# CPU contract test for the individual-brick masonry destruction simulation.
# No Voronoi or arbitrary fragment subdivision is involved: every brick is a
# separate rigid body with mortar/support bonds and deterministic checkpoints.
# Usage: scripts/test_masonry_wall_destruction.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
mkdir -p logs/masonry-destruction
OUT_DIR="${TMPDIR:-/tmp}/masonry_wall_destruction_test"
mkdir -p "$OUT_DIR"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/masonry_wall_destruction_test.cpp \
    src/geometry/physics/*.cpp \
    src/core/settings/SdfWallDestructionSettings.cpp \
    src/core/settings/SdfMasonryWallDestructionSettings.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    -o "$OUT_DIR/masonry_wall_destruction_test"
"$OUT_DIR/masonry_wall_destruction_test" | tee logs/masonry-destruction/cpu_test.log
