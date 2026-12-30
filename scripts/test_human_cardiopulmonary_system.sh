#!/usr/bin/env bash
# Task 14 CPU contract and benchmark for the complete human cardiopulmonary
# system, heart/chambers/valves/conduction/coronaries, lungs/airways/alveoli,
# pulmonary/systemic circulation, animation mechanics and SDF parity.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-cardiopulmonary
OUT="${TMPDIR:-/tmp}/human_cardiopulmonary_system_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_cardiopulmonary_system_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-cardiopulmonary/human_cardiopulmonary_system_test.log
