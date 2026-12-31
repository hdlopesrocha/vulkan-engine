#!/usr/bin/env bash
# Task 15 CPU contract and benchmark for the complete human digestive system:
# oral cavity/palate/tongue/dentition/salivary glands, pharynx/oesophagus,
# stomach, small/large intestine, liver/biliary, pancreas, peritoneum/
# mesenteries, deterministic digestive process stages, real-time SDF parity.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-digestive-system
OUT="${TMPDIR:-/tmp}/human_digestive_system_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_digestive_system_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/CharacterInstance.cpp \
    src/world/characters/CharacterGait.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-digestive-system/human_digestive_system_test.log
