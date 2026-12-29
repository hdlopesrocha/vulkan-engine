#!/usr/bin/env bash
# CPU contract test for Task 19 hierarchical wind and species motion.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_wind_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical wind test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_wind_test.cpp \
    src/world/botanical/BotanicalWindSettings.cpp \
    src/world/botanical/BotanicalWindField.cpp \
    src/world/botanical/BotanicalWindProfile.cpp \
    src/world/botanical/BotanicalWindCatalog.cpp \
    src/world/botanical/BotanicalWindDeformation.cpp \
    src/world/botanical/BotanicalWindSolver.cpp \
    src/world/botanical/BotanicalBranchLevel.cpp \
    src/world/botanical/BotanicalBranchModel.cpp \
    src/world/botanical/BotanicalBranchLod.cpp \
    src/world/botanical/BotanicalBranchProfile.cpp \
    src/world/botanical/BotanicalBranchCatalog.cpp \
    src/world/botanical/BotanicalBranchHierarchy.cpp \
    src/world/botanical/BotanicalSeed.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition -lstb -lz -lpthread \
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-wind-motion
"$OUT" | tee logs/botanical-wind-motion/test.log
