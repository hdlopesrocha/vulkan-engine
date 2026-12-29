#!/usr/bin/env bash
# CPU contract test for Task 24 procedural forest atmosphere and shafts.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_atmosphere_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical atmosphere test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_atmosphere_test.cpp \
    src/world/botanical/BotanicalAtmosphereSettings.cpp \
    src/world/botanical/BotanicalForestAtmosphere.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition -lstb -lz -lpthread \
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-forest-atmosphere
"$OUT" | tee logs/botanical-forest-atmosphere/test.log
