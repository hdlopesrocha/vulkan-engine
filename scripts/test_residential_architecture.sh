#!/usr/bin/env bash
# CPU contract test for the procedural European residential architecture system.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/civilization-architecture
OUT="${TMPDIR:-/tmp}/residential_architecture_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    $(find src/world/history -name '*.cpp' | sort) \
    $(find src/world/civilizations -name '*.cpp' ! -name '*LabScene.cpp' ! -name 'Settlement*.cpp' ! -name 'BuildingSite.cpp' ! -name 'BuildingPlacementScene.cpp' ! -name 'BuildingPlacement.cpp' ! -name 'BuildingPlacementTransform.cpp' ! -name 'BuildingWorldBounds.cpp' ! -name 'BuildingRootBudget.cpp' ! -name 'BuildingBatchStamper.cpp' ! -name 'BuildingMultiRootStamper.cpp' ! -name '*LabRecipe.cpp' | sort) \
    tests/residential_architecture_test.cpp \
    -o "$OUT"
"$OUT" | tee logs/civilization-architecture/residential_architecture_test.log
