#!/usr/bin/env bash
# Task 12 CPU contract and benchmark suite for the complete human tendon,
# ligament, aponeurosis and fascial system.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-connective-tissue
OUT="${TMPDIR:-/tmp}/human_connective_tissue_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_connective_tissue_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-connective-tissue/human_connective_tissue_test.log
