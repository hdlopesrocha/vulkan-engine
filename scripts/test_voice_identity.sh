#!/usr/bin/env bash
# CPU-only voice identity engine contract + benchmark test.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/english-voice-identity/tests logs/english-voice-identity/diagnostic
BUILD_DIR="${TMPDIR:-/tmp}/voice_identity_test_build"
FLAGS="-std=c++23 -O2 -Wall -Wextra -Werror -I."
mkdir -p "$BUILD_DIR"
if [ ! -f "$BUILD_DIR/flags.txt" ] || [ "$(cat "$BUILD_DIR/flags.txt")" != "$FLAGS" ]; then
    rm -rf "$BUILD_DIR"
    mkdir -p "$BUILD_DIR"
    printf '%s\n' "$FLAGS" > "$BUILD_DIR/flags.txt"
fi
SRCS=(src/core/io/DocumentJson.cpp src/core/io/GeoJsonValue.cpp src/core/io/JsonWriter.cpp src/core/voice/phoneme/*.cpp src/core/voice/prosody/*.cpp src/core/voice/expressive/*.cpp src/core/voice/coarticulation/*.cpp src/core/voice/formant/*.cpp src/core/voice/glottal/*.cpp src/core/voice/tract/*.cpp src/core/voice/identity/*.cpp src/core/voice/WavCodec.cpp)
OBJS=()
for src in "${SRCS[@]}"; do
    obj="$BUILD_DIR/$(basename "${src%.cpp}").o"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$(find src/core/voice -name '*.hpp' -newer "$obj" -print -quit 2>/dev/null)" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
done
g++ $FLAGS tests/voice_identity_engine_test.cpp "${OBJS[@]}" \
    -o "$BUILD_DIR/voice_identity_engine_test"
"$BUILD_DIR/voice_identity_engine_test" --wav-dir logs/english-voice-identity/diagnostic \
    | tee logs/english-voice-identity/tests/voice_identity_engine_test.log
