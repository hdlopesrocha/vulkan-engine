#!/usr/bin/env bash
# CPU acceptance test for the dedicated football-pitch SDF grass system:
# pitchGrass scene configuration, dense mown blade dimensions/density, packed
# SDF parameter parity, analytic football markings, CPU bounds and stadium
# model alignment. No Vulkan device, window or application binary.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/stadium-pitch
OUT="${TMPDIR:-/tmp}/football_stadium_pitch_test"
mkdir -p "$(dirname "$OUT")"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/football_stadium_pitch_test.cpp \
    src/geometry/sdf/types/SdfPitchGrass.cpp \
    src/geometry/sdf/types/SdfScene.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    -lstb -lz -lpthread \
    -o "$OUT"

"$OUT" | tee logs/stadium-pitch/cpu_pitch_test.log
