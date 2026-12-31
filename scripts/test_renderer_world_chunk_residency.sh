#!/usr/bin/env bash
# CPU-only acceptance suite for Phase 5 renderer/world gate coordination.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${PHASE5_RESIDENCY_LOG_DIR:-logs/renderer-world-chunk-residency}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/renderer_world_chunk_residency_test"
SANITIZE_FLAGS=()
if [ "${PHASE5_RESIDENCY_SANITIZE:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter \
    "${SANITIZE_FLAGS[@]}" -I. -Ithird_party \
    tests/renderer_world_chunk_residency_test.cpp \
    src/app/controllers/RendererChunkQuiescenceGate.cpp \
    -o "$OUT"
"$OUT" 2>&1 | tee "$LOG_DIR/test_renderer_world_chunk_residency.log"
test "${PIPESTATUS[0]}" -eq 0
