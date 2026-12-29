#!/usr/bin/env bash
# CPU contract test for Task 21 ecological communities, biomes and succession.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_community_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical community test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_community_test.cpp \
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
mkdir -p logs/botanical-ecosystems
"$OUT" | tee logs/botanical-ecosystems/test.log
