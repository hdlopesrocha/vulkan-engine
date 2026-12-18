#!/usr/bin/env bash
# Fast CPU validation for the hierarchical material mixing + vegetation
# distribution, plus the LandBrush wet/shore palette rules. No Vulkan, no
# window, no assets: compiles the engine-side Vulkan-free sources directly.
#
# Usage: scripts/test_material_mix.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/material_mix_test"
SOURCES=(
    tests/material_mix_test.cpp
    src/core/math/TileablePerlinNoise.cpp
    src/core/math/NoiseFieldCpu.cpp
    src/geometry/materials/MaterialMixLibrary.cpp
    src/geometry/materials/TextureMaterialMixer.cpp
    src/geometry/materials/MaterialMixEvaluator.cpp
    src/world/scenes/SceneMaterialGroups.cpp
    src/world/scenes/SceneVegetationRules.cpp
    src/world/vegetation/ForestConfiguration.cpp
    src/world/vegetation/VegetationDistribution.cpp
    src/world/vegetation/MaterialVegetationContext.cpp
)

g++ -std=c++20 -O2 -Wall -Wextra -I. "${SOURCES[@]}" -o "$OUT"
"$OUT"

# LandBrush palette rules (wet families at the water line, no stone paths).
LAND_OUT="${TMPDIR:-/tmp}/land_brush_test"
LAND_SOURCES=(
    tests/land_brush_test.cpp
    src/geometry/octree/terrain/LandBrush.cpp
    src/core/math/Perlin2D.cpp
    src/world/vegetation/GrassPlacement.cpp
)
g++ -std=c++20 -O2 -Wall -Wextra -I. "${LAND_SOURCES[@]}" -o "$LAND_OUT"
"$LAND_OUT"
