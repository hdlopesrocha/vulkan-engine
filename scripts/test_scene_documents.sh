#!/usr/bin/env bash
# CPU contract test for the `.vkscene` scene document format and the built-in
# scene document library (assets/scenes/*.vkscene). No Vulkan device or window.
#
# Usage: scripts/test_scene_documents.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/vkscene
OUT="${TMPDIR:-/tmp}/scene_document_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/scene_document_test.cpp \
    src/world/scenes/document/SceneJson.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    src/world/scenes/OpenWorldTerrainSettings.cpp \
    src/world/scenes/OpenWorldTerrainConfig.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/vkscene/scene_document_test.log
