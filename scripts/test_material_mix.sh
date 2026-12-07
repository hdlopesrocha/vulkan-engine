#!/usr/bin/env bash
# Fast CPU validation for the hierarchical material mixing + vegetation
# distribution. No Vulkan, no window, no assets: compiles the engine-side
# Vulkan-free sources directly.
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
    materials/MaterialMixEvaluator.cpp
    scenes/SceneMaterialGroups.cpp
    scenes/SceneVegetationRules.cpp
    vegetation/ForestConfiguration.cpp
    vegetation/VegetationDistribution.cpp
    vegetation/MaterialVegetationContext.cpp
)

g++ -std=c++20 -O2 -Wall -Wextra -I. "${SOURCES[@]}" -o "$OUT"
"$OUT"
