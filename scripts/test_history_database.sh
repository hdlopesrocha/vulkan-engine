#!/usr/bin/env bash
# CPU contract test for the European historical database (Vulkan-free).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/history
OUT="${TMPDIR:-/tmp}/history_database_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    $(find src/world/history -name '*.cpp' | sort) \
    tests/history_database_test.cpp \
    -o "$OUT"
"$OUT" | tee logs/history/history_database_test.log
