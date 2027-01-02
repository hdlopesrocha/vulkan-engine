#!/usr/bin/env bash
# CPU contract test for character anatomy persistence/schema migration:
# schema versions, v1 positional region array migration, v2 identifier-keyed
# region serialization, canonical JSON/content hash, existing character docs
# and unchanged GPU skin sidecar layout. No Vulkan device/window required.
#
# Usage: scripts/test_human_anatomy_persistence.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-anatomy-persistence
OUT="${TMPDIR:-/tmp}/human_anatomy_persistence_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_anatomy_persistence_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/CharacterSkinGpuSidecar.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/human-anatomy-persistence/human_anatomy_persistence_test.log
