#!/usr/bin/env bash
# CPU tests for the unified procedural surface runtime support (Graph compiler,
# storage planner, mapping-space packing, Graph geometry/mask validation).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/unified-surface"
mkdir -p "$OUT"
BIN="${OUT}/surface_runtime_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party/Vulkan-Headers/include \
    tests/surface_runtime_test.cpp \
    src/geometry/materials/SurfaceEffectLayer.cpp \
    src/geometry/materials/SurfaceEffectStack.cpp \
    src/geometry/materials/SurfaceEffectStore.cpp \
    src/geometry/materials/SurfaceEffectGpuPack.cpp \
    src/geometry/materials/SurfaceEffectStoragePlan.cpp \
    src/geometry/procedural/ProceduralSdfGraph.cpp \
    src/geometry/procedural/ProceduralSdfNodeOp.cpp \
    src/geometry/procedural/ProceduralSdfGraphValidation.cpp \
    src/geometry/procedural/ProceduralSdfGraphGpuPack.cpp \
    src/geometry/procedural/ProceduralSdfGraphCompiler.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$BIN"
"$BIN"
