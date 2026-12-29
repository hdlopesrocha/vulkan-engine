#!/usr/bin/env bash
# CPU contract test for Task 26 integrated environmental foundation.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_environment_field_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical environment field test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_environment_field_test.cpp \
    src/world/botanical/BotanicalClimateZone.cpp \
    src/world/botanical/BotanicalClimateWeights.cpp \
    src/world/botanical/BotanicalSoilType.cpp \
    src/world/botanical/BotanicalEnvironmentalSettings.cpp \
    src/world/botanical/BotanicalEnvironmentalRegionSummary.cpp \
    src/world/botanical/BotanicalEnvironmentalTileCache.cpp \
    src/world/botanical/BotanicalEnvironmentalField.cpp \
    src/world/botanical/BotanicalBiome.cpp \
    src/world/botanical/BotanicalStratum.cpp \
    src/world/botanical/BotanicalRegenerationStrategy.cpp \
    src/world/botanical/BotanicalSuccessionStage.cpp \
    src/world/botanical/BotanicalDisturbanceType.cpp \
    src/world/botanical/BotanicalEcologicalProfile.cpp \
    src/world/botanical/BotanicalEcologicalCatalog.cpp \
    src/world/botanical/BotanicalCommunityGenerator.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition -lstb -lz -lpthread \
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-environment
"$OUT" | tee logs/botanical-environment/test.log
