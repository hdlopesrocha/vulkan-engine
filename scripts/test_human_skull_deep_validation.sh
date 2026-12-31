#!/usr/bin/env bash
# Task 03 focused deep cranial anatomical validation contract + benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-skull-validation/tests
OUT="${TMPDIR:-/tmp}/human_skull_deep_validation_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_skull_deep_validation_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-skull-validation/tests/human_skull_deep_validation_test.log
