#!/usr/bin/env bash
# Optional real-device integration check for the miniaudio streaming bridge.
# Reports SKIP when no audio device is available in the environment.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/real-time-speech-streaming-audio/integration
BUILD_DIR="${TMPDIR:-/tmp}/streaming_miniaudio_bridge_build"
FLAGS="-std=c++23 -O2 -Wall -Wextra -Werror -pthread -I. -Ithird_party"
mkdir -p "$BUILD_DIR"
SRCS=(
    src/core/voice/phoneme/*.cpp
    src/core/voice/prosody/*.cpp src/core/voice/expressive/*.cpp src/core/voice/coarticulation/*.cpp
    src/core/voice/formant/*.cpp src/core/voice/glottal/*.cpp src/core/voice/tract/*.cpp
    src/core/voice/streaming/*.cpp
    src/app/controllers/MiniaudioSpeechAudioBackend.cpp
    third_party/miniaudio/miniaudio_impl.cpp
)
# Compile changed sources; miniaudio_impl is cached in the build dir.
MINI_OBJ="$BUILD_DIR/miniaudio_impl.o"
if [ ! -f "$MINI_OBJ" ] || [ third_party/miniaudio/miniaudio_impl.cpp -nt "$MINI_OBJ" ]; then
    g++ $FLAGS -c third_party/miniaudio/miniaudio_impl.cpp -o "$MINI_OBJ"
fi
OBJS=("$MINI_OBJ")
for src in "${SRCS[@]:0:${#SRCS[@]}-1}"; do
    obj="$BUILD_DIR/$(basename "${src%.cpp}").o"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$(find src/core/voice -name '*.hpp' -newer "$obj" -print -quit 2>/dev/null)" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
done
g++ $FLAGS tests/streaming_miniaudio_integration_test.cpp "${OBJS[@]}" \
    -o "$BUILD_DIR/streaming_miniaudio_integration_test" -ldl -lm
timeout 20s "$BUILD_DIR/streaming_miniaudio_integration_test" \
    | tee logs/real-time-speech-streaming-audio/integration/miniaudio_bridge.log
