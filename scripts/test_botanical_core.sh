#!/usr/bin/env bash
# CPU contract test for the Task 12 botanical core (species definitions,
# individual identity, hierarchical seeds, layer invalidation, serialization
# and the existing tree-generation bridge). No Vulkan device, window, bin/app
# or GPU required.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_core_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical core test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_core_test.cpp \
    src/world/botanical/BotanicalLayerType.cpp \
    src/world/botanical/BotanicalInvalidation.cpp \
    src/world/botanical/BotanicalSeed.cpp \
    src/world/botanical/BotanicalLayerConfig.cpp \
    src/world/botanical/BotanicalSpeciesDefinition.cpp \
    src/world/botanical/BotanicalSpeciesCatalog.cpp \
    src/world/botanical/BotanicalPlant.cpp \
    src/world/botanical/BotanicalPlantRuntime.cpp \
    src/world/botanical/BotanicalPlantBridge.cpp \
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
mkdir -p logs/botanical-core
"$OUT" | tee logs/botanical-core/test.log
