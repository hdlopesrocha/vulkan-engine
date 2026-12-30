#!/usr/bin/env bash
# Task 13 CPU contract and benchmark for the complete human integumentary
# system, adipose compartments, dermal/epidermal strata and appendages.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-integumentary-system
OUT="${TMPDIR:-/tmp}/human_integumentary_system_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_integumentary_system_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-integumentary-system/human_integumentary_system_test.log
