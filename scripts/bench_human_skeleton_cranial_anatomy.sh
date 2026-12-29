#!/usr/bin/env bash
# CPU performance benchmark for the complete human skeleton, dentition,
# cranial/brain anatomy and male/female/custom skeletal profiles.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-skeleton-cranial-anatomy-upgrade/measurement
OUT="${TMPDIR:-/tmp}/human_skeleton_cranial_anatomy_benchmark"

g++ -std=c++23 -O2 -I. -Ithird_party \
    tests/human_skeleton_cranial_anatomy_benchmark.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-skeleton-cranial-anatomy-upgrade/measurement/benchmark.log
