#!/usr/bin/env bash
# STADIUM-MAT-03 CPU regressions: architectural material fidelity corrections
# (facade assignment, composite splits, interior finishes/PBR/HSV/cache guard).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${STADIUM_MAT03_TEST_OUT:-logs/stadium-material-fidelity-implementation/tests}"
mkdir -p "$OUT"
BIN="${TMPDIR:-/tmp}/stadium_architectural_material_fidelity_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party \
    tests/stadium_architectural_material_fidelity_test.cpp \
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
    src/geometry/materials/TextureSetDocument.cpp \
    src/geometry/materials/MixerSetDocument.cpp \
    src/geometry/materials/SceneMaterialTable.cpp \
    src/core/settings/document/SettingsDocumentKind.cpp \
    src/world/scenes/SceneMaterialGroups.cpp \
    src/world/scenes/StadiumWeatherControls.cpp \
    src/render/gpu/resources/procedural/ProceduralMaterialActivation.cpp \
    -o "$BIN"
"$BIN" | tee "$OUT/architectural_material_fidelity_test.log"
# Existing CPU contracts must keep passing after this task.
STADIUM_MAT03_TEST_OUT="$OUT" STADIUM_PROCEDURAL_MATERIALS_LOG_DIR="$OUT" bash scripts/test_stadium_procedural_materials.sh
