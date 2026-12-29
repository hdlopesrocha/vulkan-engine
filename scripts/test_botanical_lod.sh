#!/usr/bin/env bash
# CPU contract test for Task 22 botanical LOD and vegetation streaming.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_lod_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical LOD test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_lod_test.cpp \
    src/world/botanical/BotanicalLodLevel.cpp \
    src/world/botanical/BotanicalLodPolicy.cpp \
    src/world/botanical/BotanicalLodSelector.cpp \
    src/world/botanical/BotanicalCanopyBuilder.cpp \
    src/world/botanical/BotanicalVegetationStreamer.cpp \
    src/world/botanical/BotanicalLeafShape.cpp \
    src/world/botanical/BotanicalLeafMargin.cpp \
    src/world/botanical/BotanicalPhyllotaxis.cpp \
    src/world/botanical/BotanicalLeafProfile.cpp \
    src/world/botanical/BotanicalLeafCatalog.cpp \
    src/world/botanical/BotanicalBiome.cpp \
    src/world/botanical/BotanicalStratum.cpp \
    src/world/botanical/BotanicalRegenerationStrategy.cpp \
    src/world/botanical/BotanicalSuccessionStage.cpp \
    src/world/botanical/BotanicalDisturbanceType.cpp \
    src/world/botanical/BotanicalEcologicalProfile.cpp \
    src/world/botanical/BotanicalEcologicalCatalog.cpp \
    src/world/botanical/BotanicalCommunityGenerator.cpp \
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
mkdir -p logs/botanical-lod-streaming
"$OUT" | tee logs/botanical-lod-streaming/test.log
