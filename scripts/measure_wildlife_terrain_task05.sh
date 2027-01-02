#!/usr/bin/env bash
# Build and run the Task 05 wildlife terrain-conforming locomotion CPU benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/wildlife_terrain_benchmark"
LOG_DIR="logs/wildlife-anatomy-biomechanics-task05"
mkdir -p "$LOG_DIR/metadata"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -pthread -I. -Ithird_party \
    tests/wildlife_terrain_contact_benchmark.cpp \
    src/world/wildlife/WildlifeSpeciesProfile.cpp \
    src/world/wildlife/WildlifeSpeciesCatalog.cpp \
    src/world/wildlife/WildlifeRenderSnapshot.cpp \
    src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.cpp \
    src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.cpp \
    src/world/wildlife/anatomy/WildlifeGaitProfile.cpp \
    src/world/wildlife/pose/WildlifeTransform.cpp \
    src/world/wildlife/pose/WildlifePoseInput.cpp \
    src/world/wildlife/pose/WildlifeGaitController.cpp \
    src/world/wildlife/pose/WildlifeArticulatedPose.cpp \
    src/world/wildlife/pose/WildlifePoseSolver.cpp \
    src/world/wildlife/ground/WildlifeAnalyticTerrain.cpp \
    src/world/wildlife/ground/WildlifeTerrainPatchProvider.cpp \
    src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.cpp \
    src/render/passes/wildlife/WildlifeRenderer.cpp \
    src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.cpp \
    src/core/math/HeightFunction.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/Geometry.cpp \
    -lstb -lz \
    -o "$OUT"

"$OUT" "${1:-$LOG_DIR/metadata/measurements.json}" 2>&1 | tee "$LOG_DIR/metadata/measure_wildlife_terrain.log"
