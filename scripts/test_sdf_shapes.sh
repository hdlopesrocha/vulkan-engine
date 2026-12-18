#!/usr/bin/env bash
# Build and run the standalone SDF shapes/operations test.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/sdf_shapes_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/sdf_shapes_test.cpp \
    src/geometry/sdf/operations/RevolveDistanceFunction.cpp \
    src/geometry/sdf/operations/TwistDistanceFunction.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/primitives/CappedTorusDistanceFunction.cpp \
    src/geometry/sdf/primitives/ChainLinkDistanceFunction.cpp \
    src/geometry/sdf/primitives/HexagonalPrismDistanceFunction.cpp \
    src/geometry/sdf/primitives/PrismDistanceFunction.cpp \
    src/geometry/sdf/primitives/RevolvedVesicaDistanceFunction.cpp \
    src/geometry/sdf/primitives/TriangularPrismDistanceFunction.cpp \
    src/geometry/sdf/primitives/Vesica2DDistanceFunction.cpp \
    src/geometry/text/GlyphCurve.cpp \
    src/geometry/text/GlyphOutline.cpp \
    src/geometry/text/GlyphProfile2D.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    -lz \
    -o "$OUT"

"$OUT"
