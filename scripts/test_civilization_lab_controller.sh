#!/usr/bin/env bash
# CPU contract test for the Civilization lab recipe controller and scene sync.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/civilization-architecture
OUT="${TMPDIR:-/tmp}/civilization_lab_controller_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    src/app/controllers/CivilizationLabController.cpp \
    $(find src/world/history -name '*.cpp' | sort) \
    $(find src/world/civilizations -name '*.cpp' ! -name '*LabScene.cpp' ! -name 'Settlement*.cpp' ! -name 'BuildingSite.cpp' ! -name 'BuildingPlacementScene.cpp' ! -name 'BuildingPlacement.cpp' ! -name 'BuildingPlacementTransform.cpp' ! -name 'BuildingWorldBounds.cpp' ! -name 'BuildingRootBudget.cpp' ! -name 'BuildingBatchStamper.cpp' ! -name 'BuildingMultiRootStamper.cpp' | sort) \
    tests/civilization_lab_controller_test.cpp \
    -o "$OUT"
"$OUT" | tee logs/civilization-architecture/civilization_lab_controller_test.log
