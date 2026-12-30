#!/usr/bin/env bash
# Task 11 CPU contract and benchmark suite for the complete human muscular
# system: inventory, bilateral consistency, anatomical metadata, attachment
# architecture, deformation/joint crossing, tendon continuity, SDF/Lipschitz,
# CPU/GPU packed parity, memory and measured CPU timings.
#
# Usage: scripts/test_human_muscular_system.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-muscular-system
OUT="${TMPDIR:-/tmp}/human_muscular_system_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_muscular_system_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-muscular-system/human_muscular_system_test.log
