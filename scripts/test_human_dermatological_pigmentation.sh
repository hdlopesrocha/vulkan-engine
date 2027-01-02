#!/usr/bin/env bash
# CPU contract test for Task 04 advanced dermatological pigmentation:
# reduced-basis chromophore model, legacy compatibility, schema-4 persistence
# migrations, version-3 GPU sidecar + legacy v1/v2 decoding parity, diagnostic
# mode ids and shader source contracts. No Vulkan device/window required.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/human-dermatological-pigmentation
OUT="${TMPDIR:-/tmp}/human_skin_pigmentation_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_skin_pigmentation_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/CharacterSkinGpuSidecar.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-dermatological-pigmentation/human_skin_pigmentation_test.log
