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
    materials/MaterialMixLibrary.cpp \
    materials/TextureMaterialMixer.cpp \
    materials/MaterialMixEvaluator.cpp \
    math/NoiseFieldCpu.cpp \
    math/TileablePerlinNoise.cpp \
    vegetation/ForestConfiguration.cpp \
    vegetation/VegetationDistribution.cpp \
    vegetation/MaterialVegetationContext.cpp \
    -o "$OUT"

echo "=== running ==="
"$OUT"
