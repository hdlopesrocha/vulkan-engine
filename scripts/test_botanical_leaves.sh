#!/usr/bin/env bash
# CPU contract test for Task 14 species-aware leaf morphology, materials,
# deterministic distribution and foliage-layer integration.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_leaf_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical leaf test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_leaf_test.cpp \
    src/world/botanical/BotanicalLeafShape.cpp \
    src/world/botanical/BotanicalLeafMargin.cpp \
    src/world/botanical/BotanicalPhyllotaxis.cpp \
    src/world/botanical/BotanicalLeafProfile.cpp \
    src/world/botanical/BotanicalLeafCatalog.cpp \
    src/world/botanical/BotanicalLeafDistribution.cpp \
    src/world/botanical/BotanicalSeed.cpp \
    src/world/trees/species/TreeAgeProfile.cpp \
    src/world/trees/species/TreeSpeciesRegistry.cpp \
    src/world/trees/species/TreeSpeciesPresets.cpp \
    src/world/trees/TreeParametersValidator.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition -lstb -lz -lpthread \
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-leaf-morphology
"$OUT" | tee logs/botanical-leaf-morphology/test.log
