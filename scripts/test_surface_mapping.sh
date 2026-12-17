#!/usr/bin/env bash
# CPU math test for the surface texture mapping subsystem.
set -euo pipefail
cd "$(dirname "$0")/.."
BIN="${TMPDIR:-/tmp}/surface_mapping_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    -ffunction-sections -fdata-sections \
    tests/surface_mapping_test.cpp \
    mapping/SurfaceMappingGeodesic.cpp \
    mapping/SurfaceMappingSdf.cpp \
    mapping/detail/SurfaceMappingChartBuilder.cpp \
    mapping/detail/SurfaceMappingBuild.cpp \
    scenes/SceneMaterialTable.cpp \
    services/ProceduralTextureCatalog.cpp \
    services/ProceduralTextureFamily.cpp \
    -Wl,--gc-sections -o "$BIN"
"$BIN"
