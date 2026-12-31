#!/usr/bin/env bash
# Task 08 complete anatomical upper limbs and hands CPU contract + benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-upper-limbs-hands/tests
OUT="${TMPDIR:-/tmp}/human_upper_limbs_hands_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_upper_limbs_hands_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-upper-limbs-hands/tests/human_upper_limbs_hands_test.log
