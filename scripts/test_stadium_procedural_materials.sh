#!/usr/bin/env bash
# CPU contract for Football Stadium procedural materials, weathering controls,
# floodlight spot encoding and reflection/PBR formulas.
set -euo pipefail
cd "$(dirname "$0")/.."
LOGDIR="${STADIUM_PROCEDURAL_MATERIALS_LOG_DIR:-logs/stadium-material-correction}"
mkdir -p "$LOGDIR"
OUT="${TMPDIR:-/tmp}/stadium_procedural_materials_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party \
    tests/stadium_procedural_materials_test.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/geometry/materials/MaterialMixLibrary.cpp \
    src/geometry/materials/TextureMaterialMixer.cpp \
    src/world/scenes/SceneMaterialGroups.cpp \
    src/world/scenes/StadiumWeatherControls.cpp \
    -o "$OUT"
"$OUT" | tee "$LOGDIR/cpu_material_test.log"
