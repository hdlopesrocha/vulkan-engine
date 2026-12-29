#!/usr/bin/env bash
# CPU contract test for Task 20 procedural ground cover.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_ground_cover_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical ground cover test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_ground_cover_test.cpp \
    src/world/botanical/BotanicalGroundCategory.cpp \
    src/world/botanical/BotanicalGroundSpeciesProfile.cpp \
    src/world/botanical/BotanicalGroundCatalog.cpp \
    src/world/botanical/BotanicalGroundCover.cpp \
    src/world/botanical/BotanicalForestLitter.cpp \
    src/world/botanical/BotanicalRootTerrain.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition -lstb -lz -lpthread \
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-ground-cover
"$OUT" | tee logs/botanical-ground-cover/test.log
