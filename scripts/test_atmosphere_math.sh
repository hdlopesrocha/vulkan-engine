#!/usr/bin/env bash
# Mathematical validation for the atmospheric model (pure CPU, no Vulkan).
#
# Compiles tests/atmosphere_math_test.cpp with the same standard/flags the
# engine uses for its own translation units and runs it. No dependencies
# beyond g++: the test mirrors shaders/includes/weather/Atmosphere.glsl line by
# line, so it can assert NaN/underflow/monotonicity properties that a GPU
# render pass cannot.
#
# Usage: scripts/test_atmosphere_math.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/atmosphere_math_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building atmosphere math test ==="
g++ -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter \
    tests/atmosphere_math_test.cpp -o "$OUT"

echo "=== running ==="
"$OUT"
