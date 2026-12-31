#!/usr/bin/env bash
# Task 10 complete human skeletal system integration and validation suite.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-skeleton-complete-integration/tests
OUT="${TMPDIR:-/tmp}/human_skeleton_complete_integration_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_skeleton_complete_integration_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-skeleton-complete-integration/tests/human_skeleton_complete_integration_test.log
