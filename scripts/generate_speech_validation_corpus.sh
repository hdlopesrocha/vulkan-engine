#!/usr/bin/env bash
# Builds and runs the deterministic procedural speech listening corpus
# generator, objective WAV metrics/integrity checker and deterministic rerun.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="logs/speech-engine-validation"
mkdir -p "$ROOT/audio" "$ROOT/manifests" "$ROOT/metrics" "$ROOT/tests" "$ROOT/logs"
BUILD_DIR="${TMPDIR:-/tmp}/speech_validation_corpus_build"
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
    "${VOICE_SRCS[@]}"
)
OBJS=()
for src in "${SRCS[@]}"; do
    obj="$BUILD_DIR/$(printf '%s' "$src" | tr '/' '_').o"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$(find src/core/voice -name '*.hpp' -newer "$obj" -print -quit 2>/dev/null)" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
done
g++ $FLAGS tests/speech_validation_corpus_generator.cpp "${OBJS[@]}" \
    -o "$BUILD_DIR/speech_validation_corpus_generator" -pthread
"$BUILD_DIR/speech_validation_corpus_generator" --out-dir "$ROOT" \
    | tee "$ROOT/tests/corpus_generator.log"
python3 scripts/speech_validation_metrics.py --root "$ROOT" \
    | tee "$ROOT/tests/corpus_metrics.log"
DET_ROOT="$ROOT/.determinism"
rm -rf "$DET_ROOT"
"$BUILD_DIR/speech_validation_corpus_generator" --out-dir "$DET_ROOT" \
    > "$ROOT/tests/corpus_determinism_generator.log"
python3 scripts/speech_validation_metrics.py --root "$ROOT" \
    --compare-root "$DET_ROOT" \
    | tee "$ROOT/tests/corpus_determinism_check.log"
rm -rf "$DET_ROOT"
