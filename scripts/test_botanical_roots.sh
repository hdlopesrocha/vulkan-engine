#!/usr/bin/env bash
# CPU contract test for Task 16 species-specific procedural root systems.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_roots_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical roots test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_roots_test.cpp \
    src/world/botanical/BotanicalRootModel.cpp \
    src/world/botanical/BotanicalRootOrder.cpp \
    src/world/botanical/BotanicalRootLod.cpp \
    src/world/botanical/BotanicalRootTerrain.cpp \
    src/world/botanical/BotanicalRootProfile.cpp \
    src/world/botanical/BotanicalRootCatalog.cpp \
    src/world/botanical/BotanicalRootSystem.cpp \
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
mkdir -p logs/botanical-root-systems
"$OUT" | tee logs/botanical-root-systems/test.log
