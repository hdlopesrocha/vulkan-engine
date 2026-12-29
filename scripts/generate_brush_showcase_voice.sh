#!/usr/bin/env bash
# Build and run the CPU-only Brush Showcase narration generator. All spoken
# audio is synthesized by the engine's existing anatomical builtin provider
# (BuiltinFormantSpeechProvider through SpeechSynthesisService); no external
# TTS/network service is used. Outputs tracked WAV/timing/manifest assets under
# assets/animations/brush_showcase/voice/.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/brush_showcase_voice_generator"
LOG_DIR="logs/brush-showcase/voice"
VOICE_DIR="assets/animations/brush_showcase/voice"
mkdir -p "$LOG_DIR" "$VOICE_DIR"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -pthread -I. -Ithird_party \
    tests/brush_showcase_voice_generator.cpp \
    src/core/voice/*.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -o "$OUT"

"$OUT" --output-dir "$VOICE_DIR" 2>&1 | tee "$LOG_DIR/generate_voice.log"
