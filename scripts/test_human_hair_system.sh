#!/usr/bin/env bash
# CPU contract test for Task 05 human hair biology and procedural hair system:
# validated HairBiologyProfile, independent linear-light hair pigmentation,
# schema-5 persistence/migration, deterministic variation, compact bounded GPU
# fibre packing/BVH parity, surface follicle attachment/hairless regions,
# facial/body coverage, shader source contracts and appended diagnostics.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-hair-system/tests
OUT="${TMPDIR:-/tmp}/human_hair_system_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_hair_system_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-hair-system/tests/human_hair_system_test.log
