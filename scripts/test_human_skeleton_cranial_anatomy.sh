#!/usr/bin/env bash
# CPU-only contract and anthropometric measurement test for the complete human
# skeletal reconstruction, male/female/custom skeletal profiles, dentition,
# brain/cranial anatomy, validation modes and performance budgets.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-skeleton-cranial-anatomy-upgrade
OUT="${TMPDIR:-/tmp}/human_skeleton_cranial_anatomy_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_skeleton_cranial_anatomy_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-skeleton-cranial-anatomy-upgrade/cpu_test.log
