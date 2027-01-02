#!/usr/bin/env bash
# CPU contract test for procedural historical agriculture and rural landscapes.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/civilization-architecture
OUT="${TMPDIR:-/tmp}/historical_agriculture_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    $(find src/world/history -name '*.cpp' | sort) \
    $(find src/world/civilizations -name '*.cpp' ! -name '*LabScene.cpp' ! -name 'Settlement*.cpp' ! -name 'BuildingSite.cpp' ! -name 'BuildingPlacementScene.cpp' ! -name 'BuildingPlacement.cpp' ! -name 'BuildingPlacementTransform.cpp' ! -name 'BuildingWorldBounds.cpp' ! -name 'BuildingRootBudget.cpp' ! -name 'BuildingBatchStamper.cpp' ! -name 'BuildingMultiRootStamper.cpp' ! -name '*LabRecipe.cpp' | sort) \
    src/world/civilizations/AgricultureLabRecipe.cpp \
    tests/historical_agriculture_test.cpp \
    -o "$OUT"
"$OUT" | tee logs/civilization-architecture/historical_agriculture_test.log
