#!/usr/bin/env bash
# Runtime validation for offline speech synthesis/cache, WAV integrity,
# MiniaudioSpeechAudioBackend playback/streaming and explicit no-audio fallback.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/speech-engine-validation/runtime logs/speech-engine-validation/tests
BUILD_DIR="${TMPDIR:-/tmp}/speech_runtime_audio_test_build"
FLAGS="-std=c++23 -O2 -Wall -Wextra -Werror -pthread -I. -Ithird_party"
mkdir -p "$BUILD_DIR"
if [ ! -f "$BUILD_DIR/flags.txt" ] || [ "$(cat "$BUILD_DIR/flags.txt")" != "$FLAGS" ]; then
    rm -rf "$BUILD_DIR"
    mkdir -p "$BUILD_DIR"
    printf '%s\n' "$FLAGS" > "$BUILD_DIR/flags.txt"
fi
mapfile -t VOICE_SRCS < <(find src/core/voice -name '*.cpp' | sort)
SRCS=(
    src/core/io/DocumentJson.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/io/JsonWriter.cpp
    src/app/controllers/MiniaudioSpeechAudioBackend.cpp
    "${VOICE_SRCS[@]}"
)
MINI_OBJ="$BUILD_DIR/miniaudio_impl.o"
if [ ! -f "$MINI_OBJ" ] || [ third_party/miniaudio/miniaudio_impl.cpp -nt "$MINI_OBJ" ]; then
    g++ $FLAGS -c third_party/miniaudio/miniaudio_impl.cpp -o "$MINI_OBJ"
fi
OBJS=("$MINI_OBJ")
for src in "${SRCS[@]}"; do
    obj="$BUILD_DIR/$(printf '%s' "$src" | tr '/' '_').o"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$(find src/core/voice src/app/controllers/MiniaudioSpeechAudioBackend.hpp -name '*.hpp' -newer "$obj" -print -quit 2>/dev/null)" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
done
g++ $FLAGS tests/speech_runtime_audio_test.cpp "${OBJS[@]}" \
    -o "$BUILD_DIR/speech_runtime_audio_test" -ldl -lm
"$BUILD_DIR/speech_runtime_audio_test" \
    --out-dir logs/speech-engine-validation/runtime \
    | tee logs/speech-engine-validation/tests/speech_runtime_audio_test.log
VULKAN_NO_AUDIO=1 "$BUILD_DIR/speech_runtime_audio_test" \
    --out-dir logs/speech-engine-validation/runtime \
    | tee logs/speech-engine-validation/tests/speech_runtime_audio_fallback_test.log
