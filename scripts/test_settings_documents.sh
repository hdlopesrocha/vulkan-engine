#!/usr/bin/env bash
# CPU contract test for the complete `.vksettings` application settings
# document and Minimal/Maximum graphics profiles. No Vulkan device/window.
#
# Usage: scripts/test_settings_documents.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/vksettings
OUT="${TMPDIR:-/tmp}/settings_document_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    tests/settings_document_test.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"
"$OUT" | tee logs/vksettings/settings_document_test.log
