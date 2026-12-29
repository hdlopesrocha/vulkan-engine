#!/usr/bin/env bash
# CPU-only glottal source tests + diagnostics/benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/real-time-speech-glottal-source/tests logs/real-time-speech-glottal-source/diagnostic
BUILD_DIR="${TMPDIR:-/tmp}/glottal_source_test_build"
FLAGS="-std=c++23 -O2 -Wall -Wextra -Werror -pthread -I."
mkdir -p "$BUILD_DIR"
if [ ! -f "$BUILD_DIR/flags.txt" ] || [ "$(cat "$BUILD_DIR/flags.txt")" != "$FLAGS" ]; then
    rm -rf "$BUILD_DIR"; mkdir -p "$BUILD_DIR"; printf '%s\n' "$FLAGS" > "$BUILD_DIR/flags.txt"
fi
SRCS=(src/core/voice/phoneme/*.cpp src/core/voice/prosody/*.cpp src/core/voice/expressive/*.cpp src/core/voice/coarticulation/*.cpp src/core/voice/formant/*.cpp src/core/voice/glottal/*.cpp src/core/voice/tract/*.cpp src/core/voice/identity/*.cpp src/core/voice/streaming/*.cpp src/core/io/DocumentJson.cpp src/core/io/GeoJsonValue.cpp src/core/io/JsonWriter.cpp src/core/voice/WavCodec.cpp)
OBJS=()
for src in "${SRCS[@]}"; do
    obj="$BUILD_DIR/$(basename "${src%.cpp}").o"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$(find src/core/voice -name '*.hpp' -newer "$obj" -print -quit 2>/dev/null)" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
done
g++ $FLAGS tests/glottal_source_test.cpp "${OBJS[@]}" -o "$BUILD_DIR/glottal_source_test"
timeout 90s "$BUILD_DIR/glottal_source_test" --wav-dir logs/real-time-speech-glottal-source/diagnostic \
    | tee logs/real-time-speech-glottal-source/tests/glottal_source_test.log
