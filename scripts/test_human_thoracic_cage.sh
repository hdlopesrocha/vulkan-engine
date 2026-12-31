#!/usr/bin/env bash
# Task 06 complete anatomical thoracic cage CPU contract + benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-thoracic-cage/tests
OUT="${TMPDIR:-/tmp}/human_thoracic_cage_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_thoracic_cage_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-thoracic-cage/tests/human_thoracic_cage_test.log
