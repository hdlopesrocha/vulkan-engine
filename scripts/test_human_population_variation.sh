#!/usr/bin/env bash
# CPU contract tests for population reference profiles and deterministic
# individual variation (Task 03): dataset integrity, correlated sampling,
# anatomical integration/persistence and large-sample statistics.
# No Vulkan device/window/rendering is used.
#
# Usage: scripts/test_human_population_variation.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-population-variation
OUT="${TMPDIR:-/tmp}/human_population_variation_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_population_variation_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/geometry/character/*.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-population-variation/human_population_variation_test.log
