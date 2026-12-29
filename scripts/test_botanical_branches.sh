#!/usr/bin/env bash
# CPU contract test for Task 15 species-specific branch architecture.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_branch_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical branch test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_branch_test.cpp \
    src/world/botanical/BotanicalBranchLevel.cpp \
    src/world/botanical/BotanicalBranchModel.cpp \
    src/world/botanical/BotanicalBranchLod.cpp \
    src/world/botanical/BotanicalBranchProfile.cpp \
    src/world/botanical/BotanicalBranchCatalog.cpp \
    src/world/botanical/BotanicalBranchHierarchy.cpp \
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
mkdir -p logs/botanical-branch-architecture
"$OUT" | tee logs/botanical-branch-architecture/test.log
