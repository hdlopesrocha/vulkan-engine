#!/usr/bin/env bash
# CPU contract test for Task 13 species-aware bark and wood generation.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_bark_wood_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical bark/wood test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_bark_wood_test.cpp \
    src/world/botanical/BotanicalBarkModel.cpp \
    src/world/botanical/BotanicalBarkProfile.cpp \
    src/world/botanical/BotanicalWoodProfile.cpp \
    src/world/botanical/BotanicalBarkCatalog.cpp \
    src/world/botanical/BotanicalBarkMaterial.cpp \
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
mkdir -p logs/botanical-bark-wood
"$OUT" | tee logs/botanical-bark-wood/test.log
