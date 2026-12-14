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
    text/FontFace.cpp text/GlyphAtlas.cpp text/GlyphCache.cpp \
    text/GlyphCurve.cpp text/GlyphDistanceFunction.cpp \
    text/GlyphOutline.cpp text/GlyphSdf.cpp text/TextDistanceFunction.cpp \
    text/TextObject.cpp \
    sdf/types/SdfScene.cpp sdf/operations/MultiUnionDistanceFunction.cpp \
    math/geometry/Transformation.cpp math/geometry/BoundingSphere.cpp \
    math/geometry/BoundingCube.cpp math/geometry/BoundingBox.cpp \
    math/geometry/AbstractBoundingBox.cpp math/Math.cpp \
    -l:libfreetype.so.6 -l:libharfbuzz.so.0 -lz \
    -o "$OUT"

"$OUT"
