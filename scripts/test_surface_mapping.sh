#!/usr/bin/env bash
# CPU math test for the surface texture mapping subsystem.
set -euo pipefail
cd "$(dirname "$0")/.."
BIN="${TMPDIR:-/tmp}/surface_mapping_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    -ffunction-sections -fdata-sections \
    tests/surface_mapping_test.cpp \
    src/geometry/mapping/SurfaceMappingGeodesic.cpp \
    src/geometry/mapping/SurfaceMappingSdf.cpp \
    src/geometry/mapping/detail/SurfaceMappingChartBuilder.cpp \
    src/geometry/mapping/detail/SurfaceMappingBuild.cpp \
    src/geometry/materials/SceneMaterialTable.cpp \
    src/core/settings/document/SettingsDocumentKind.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/DocumentJson.cpp \
    src/geometry/materials/MixerSetDocument.cpp \
    src/geometry/materials/TextureSetDocument.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    -Wl,--gc-sections -o "$BIN"
"$BIN"
