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
    math/TileablePerlinNoise.cpp
    math/NoiseFieldCpu.cpp
    materials/MaterialMixLibrary.cpp
    materials/TextureMaterialMixer.cpp
    materials/MaterialMixEvaluator.cpp
    scenes/SceneMaterialGroups.cpp
    scenes/SceneVegetationRules.cpp
    vegetation/ForestConfiguration.cpp
    vegetation/VegetationDistribution.cpp
    vegetation/MaterialVegetationContext.cpp
)

g++ -std=c++20 -O2 -Wall -Wextra -I. "${SOURCES[@]}" -o "$OUT"
"$OUT"

# LandBrush palette rules (wet families at the water line, no stone paths).
LAND_OUT="${TMPDIR:-/tmp}/land_brush_test"
LAND_SOURCES=(
    tests/land_brush_test.cpp
    utils/LandBrush.cpp
    utils/GrassPlacement.cpp
)
g++ -std=c++20 -O2 -Wall -Wextra -I. "${LAND_SOURCES[@]}" -o "$LAND_OUT"
"$LAND_OUT"
