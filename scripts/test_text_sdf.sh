#!/usr/bin/env bash
# Font-to-SDF text CPU test: FreeType/HarfBuzz, exact outline SDF, extruded
# glyph fields, per-glyph bounds, composition and cache reuse.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/text_sdf_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter \
    -I. -Ithird_party \
    -Ithird_party/freetype/include/freetype2 \
    -Ithird_party/harfbuzz/include/harfbuzz \
    tests/text_sdf_test.cpp \
    src/geometry/text/FontFace.cpp src/geometry/text/GlyphAtlas.cpp src/geometry/text/GlyphCache.cpp \
    src/geometry/text/GlyphCurve.cpp src/geometry/text/GlyphDistanceFunction.cpp \
    src/geometry/text/GlyphOutline.cpp src/geometry/text/GlyphSdf.cpp src/geometry/text/TextDistanceFunction.cpp \
    src/geometry/text/TextObject.cpp \
    src/geometry/sdf/types/SdfScene.cpp src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
    src/core/math/geometry/Transformation.cpp src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp src/core/math/Math.cpp \
    -l:libfreetype.so.6 -l:libharfbuzz.so.0 -lz \
    -o "$OUT"

"$OUT"
