#!/usr/bin/env bash
# Build/run the Phase 2 geological formation diagnostic map fixture for both
# Open World generators and selected refinement levels. Writes PPM maps and
# summaries under logs/geological-terrain-formation/debug-maps and converts
# them to PNG with ffmpeg when available.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/geological_formation_debug_maps"
BASE="logs/geological-terrain-formation/debug-maps"
mkdir -p "$BASE"

g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party \
    tests/geological_formation_debug_maps.cpp \
    src/world/terrain/GeologicalTerrainSurface.cpp \
    src/world/terrain/TerrainColumnGrid.cpp \
    src/world/terrain/OpenWorldSurface.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
    src/world/terrain/FibonacciTerrainCurve.cpp \
    src/world/terrain/FibonacciCurveNetwork.cpp \
    src/world/terrain/FibonacciTerrainSurface.cpp \
    src/world/environment/EnvironmentalField.cpp \
    src/world/climate/ClimateConfig.cpp \
    src/world/climate/ClimatePreset.cpp \
    src/world/climate/ClimateSeason.cpp \
    src/world/climate/ClimateWeatherState.cpp \
    src/world/climate/ClimateWeatherModifiers.cpp \
    src/world/climate/ClimateField.cpp \
    src/world/hydrology/HydrologyField.cpp \
    src/world/linear/LinearFeatureCurve.cpp \
    src/world/hydrology/HydrologyConfig.cpp \
    src/world/hydrology/HydrologyFlowAlgorithm.cpp \
    src/world/hydrology/HydrologyDepressionMode.cpp \
    src/world/hydrology/HydrologyFlowDirection.cpp \
    src/world/hydrology/HydrologyChannelClass.cpp \
    src/world/hydrology/HydrologyLakeClass.cpp \
    src/world/hydrology/HydrologyWetnessClass.cpp \
    src/world/environment/EnvironmentFieldConfig.cpp \
    src/world/environment/GeologicalFormation.cpp \
    src/world/environment/GeologicalFormationClass.cpp \
    src/world/environment/GeologicalFormationConfig.cpp \
    src/world/environment/GeologicalClass.cpp \
    src/world/environment/SoilClass.cpp \
    src/world/scenes/OpenWorldTerrainConfig.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/math/Perlin2D.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/operations/IntersectedDistanceFunction.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    -lstb -lz \
    -o "$OUT"

{
    for algorithm in classic fibonacci; do
        "$OUT" --algorithm "$algorithm" --output "$BASE/$algorithm/refinement4" \
            --refinement 4 --lod-limit 4
    done
    for refinement in 1 2 3; do
        "$OUT" --algorithm classic \
            --output "$BASE/classic/refinement$refinement" \
            --refinement "$refinement" --lod-limit 4
    done
} 2>&1 | tee "$BASE/generate.log"

if command -v ffmpeg >/dev/null 2>&1; then
    while IFS= read -r ppm; do
        png="${ppm%.ppm}.png"
        ffmpeg -nostdin -y -v error -i "$ppm" "$png"
    done < <(find "$BASE" -name '*.ppm' | sort)
fi
