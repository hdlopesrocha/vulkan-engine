#!/usr/bin/env bash
# Reusable explicit-weight Texture Mixer: CPU evaluation, sharing, painting,
# vegetation and GPU layout parity. No Vulkan device or window.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/texture_mixer_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building texture mixer test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/texture_mixer_test.cpp \
    src/geometry/materials/MaterialMixLibrary.cpp \
    src/geometry/materials/TextureMaterialMixer.cpp \
    src/geometry/materials/MaterialMixEvaluator.cpp \
    src/core/math/NoiseFieldCpu.cpp \
    src/core/math/TileablePerlinNoise.cpp \
    src/world/vegetation/ForestConfiguration.cpp \
    src/world/vegetation/VegetationDistribution.cpp \
    src/world/vegetation/MaterialVegetationContext.cpp \
    -o "$OUT"

echo "=== running ==="
"$OUT"
