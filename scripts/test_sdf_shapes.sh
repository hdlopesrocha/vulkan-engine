#!/usr/bin/env bash
# Build and run the standalone SDF shapes/operations test.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/sdf_shapes_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/sdf_shapes_test.cpp \
    sdf/operations/RevolveDistanceFunction.cpp \
    sdf/operations/TwistDistanceFunction.cpp \
    sdf/primitives/BoxDistanceFunction.cpp \
    sdf/primitives/CappedTorusDistanceFunction.cpp \
    sdf/primitives/ChainLinkDistanceFunction.cpp \
    sdf/primitives/HexagonalPrismDistanceFunction.cpp \
    sdf/primitives/PrismDistanceFunction.cpp \
    sdf/primitives/RevolvedVesicaDistanceFunction.cpp \
    sdf/primitives/TriangularPrismDistanceFunction.cpp \
    sdf/primitives/Vesica2DDistanceFunction.cpp \
    text/GlyphCurve.cpp \
    text/GlyphOutline.cpp \
    text/GlyphProfile2D.cpp \
    math/geometry/Transformation.cpp \
    math/geometry/BoundingSphere.cpp \
    math/geometry/BoundingCube.cpp \
    math/geometry/BoundingBox.cpp \
    math/geometry/AbstractBoundingBox.cpp \
    math/geometry/Geometry.cpp \
    math/Math.cpp \
    -lz \
    -o "$OUT"

"$OUT"
