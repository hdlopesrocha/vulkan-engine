#!/usr/bin/env bash
# CPU-only contract test for the original English phoneme frontend.
# Usage: scripts/test_english_phoneme.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/english-phoneme-engine/tests
BUILD_DIR="${TMPDIR:-/tmp}/english_phoneme_test_build"
FLAGS="-std=c++23 -O2 -Wall -Wextra -Werror -I."
mkdir -p "$BUILD_DIR"
if [ ! -f "$BUILD_DIR/flags.txt" ] || [ "$(cat "$BUILD_DIR/flags.txt")" != "$FLAGS" ]; then
    rm -rf "$BUILD_DIR"
    mkdir -p "$BUILD_DIR"
    printf '%s\n' "$FLAGS" > "$BUILD_DIR/flags.txt"
fi
SRCS=(src/core/voice/phoneme/*.cpp)
OBJS=()
for src in "${SRCS[@]}"; do
    obj="$BUILD_DIR/$(basename "${src%.cpp}").o"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$(find src/core/voice -name '*.hpp' -newer "$obj" -print -quit 2>/dev/null)" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
done
g++ $FLAGS tests/english_phoneme_engine_test.cpp "${OBJS[@]}" \
    -o "$BUILD_DIR/english_phoneme_engine_test"
"$BUILD_DIR/english_phoneme_engine_test" | tee logs/english-phoneme-engine/tests/english_phoneme_engine_test.log
