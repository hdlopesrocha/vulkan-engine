#!/usr/bin/env bash
# CPU contract test for the advanced multilayer human anatomy system:
# expanded skeleton/regions/catalogues, fat/skin/face/hand/foot/posture,
# multilayer grouped SDF evaluation, incremental deformation, breathing,
# extended 4 s gait and profile JSON/hash. No Vulkan device/window/app.
#
# Usage: scripts/test_human_anatomy.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-anatomy
OUT="${TMPDIR:-/tmp}/human_anatomy_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_anatomy_test.cpp \
    src/core/character/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-anatomy/human_anatomy_test.log
