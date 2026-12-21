#!/usr/bin/env bash
# CPU integration test for the built-in football-stadium scene: document
# contract, data-driven scene program octree population/root budget, named Seats layer impostor
# binding and deterministic regeneration. No Vulkan device or window.
#
# Usage: scripts/test_football_stadium_scene.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/football-stadium
OUT="${TMPDIR:-/tmp}/football_stadium_scene_test"
mkdir -p "$(dirname "$OUT")"

SDF_SRCS=$(find src/geometry/sdf -name '*.cpp' | sort)
EXPR_SRCS=$(find src/core/expr -name '*.cpp' | sort)
PROGRAM_SRCS=$(find src/world/scenes/program -name '*.cpp' | sort)
OCTREE_SRCS=$(find src/geometry/octree -maxdepth 1 -name '*.cpp' | sort)
TERRAIN_SRCS=$(find src/geometry/octree/terrain -maxdepth 1 -name '*.cpp' | sort)
MATH_SRCS=$(find src/core/math -maxdepth 1 -name '*.cpp' | sort)
GEOM_SRCS=$(find src/core/math/geometry -maxdepth 1 -name '*.cpp' | sort)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    -Ithird_party/freetype/include/freetype2 \
    -Ithird_party/harfbuzz/include/harfbuzz \
    tests/football_stadium_scene_test.cpp \
    $EXPR_SRCS $PROGRAM_SRCS \
    src/world/scenes/document/SceneJson.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    src/world/layers/SdfModelImpostor.cpp \
    src/geometry/text/FontFace.cpp \
    src/geometry/text/GlyphAtlas.cpp \
    src/geometry/text/GlyphCache.cpp \
    src/geometry/text/GlyphCurve.cpp \
    src/geometry/text/GlyphDistanceFunction.cpp \
    src/geometry/text/GlyphOutline.cpp \
    src/geometry/text/GlyphProfile2D.cpp \
    src/geometry/text/GlyphSdf.cpp \
    src/geometry/text/TextDistanceFunction.cpp \
    src/geometry/text/TextObject.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    $SDF_SRCS $OCTREE_SRCS $TERRAIN_SRCS $MATH_SRCS $GEOM_SRCS \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition \
    -l:libfreetype.so.6 -l:libharfbuzz.so.0 -lstb -lz -lpthread \
    -o "$OUT"

"$OUT" | tee logs/football-stadium/cpu_scene_test.log
