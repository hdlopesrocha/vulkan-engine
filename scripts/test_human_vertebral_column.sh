#!/usr/bin/env bash
# Task 05 complete anatomical vertebral column CPU contract + benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-vertebral-column/tests
OUT="${TMPDIR:-/tmp}/human_vertebral_column_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_vertebral_column_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-vertebral-column/tests/human_vertebral_column_test.log
