#!/usr/bin/env bash
# CPU-only standalone benchmark/correctness runner for Task M2 Morton-coherent
# ray batching feasibility prototype. No Vulkan/GPU/app/renderer dependency.
# Default invocation runs the manageable smoke matrix; pass --full for the
# explicit full matrix, --representative for the 1M-ray representative matrix,
# or --correctness for the automated correctness suite only.
set -euo pipefail
cd "$(dirname "$0")/.."

MODE_DEFAULT="--smoke"
HAS_MODE=0
LOG_DIR="logs/morton-coherent-ray-batching/m2-cpu-feasibility"
ARGS=("$@")
for ((i=0; i<${#ARGS[@]}; ++i)); do
    a="${ARGS[$i]}"
    case "$a" in
        --smoke|--full|--representative|--correctness|--correctness-only)
            HAS_MODE=1
            ;;
        --output)
            if ((i + 1 < ${#ARGS[@]})); then LOG_DIR="${ARGS[$((i+1))]}"; fi
            ;;
    esac
done
mkdir -p "$LOG_DIR"

OUT_BIN="${TMPDIR:-/tmp}/morton_ray_batching_bench"
FLAGS=(-std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter)
if [ "${MORTON_RAY_BATCHING_SANITIZE:-0}" = "1" ]; then
    FLAGS+=(-fsanitize=address,undefined -fno-omit-frame-pointer)
    OUT_BIN="${OUT_BIN}_san"
    export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:abort_on_error=1}"
    export UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1}"
fi

BASELINE="$(git rev-parse HEAD)"
FLAGS_STR="${FLAGS[*]}"
{
    echo "# M2 Morton-coherent ray batching CPU feasibility environment"
    echo "date_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "baseline_commit=$BASELINE"
    echo "git_branch=$(git branch --show-current 2>/dev/null || true)"
    echo "os=$(grep PRETTY_NAME /etc/os-release 2>/dev/null || true)"
    echo "kernel=$(uname -a)"
    echo "cpu=$(grep -m1 'model name' /proc/cpuinfo 2>/dev/null || true)"
    echo "logical_cpus=$(nproc 2>/dev/null || true)"
    echo "governor=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)"
    echo "affinity=$(taskset -pc $$ 2>/dev/null || true)"
    echo "compiler=$(g++ --version | head -1)"
    echo "build_flags=$FLAGS_STR"
    echo "sanitize=${MORTON_RAY_BATCHING_SANITIZE:-0}"
    echo "binary=$OUT_BIN"
} > "$LOG_DIR/environment.txt"

echo "[m2] compiling tests/morton_ray_batching_bench.cpp"
g++ "${FLAGS[@]}" -I. -Ithird_party \
    tests/morton_ray_batching_bench.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    -o "$OUT_BIN" 2>&1 | tee "$LOG_DIR/compile.log"
test "${PIPESTATUS[0]}" -eq 0

RUN_ARGS=("${ARGS[@]}")
if [ "$HAS_MODE" -eq 0 ]; then
    RUN_ARGS+=("$MODE_DEFAULT")
fi
RUN_ARGS+=(--baseline-commit "$BASELINE" --build-flags "$FLAGS_STR")
# If --output was supplied, LOG_DIR already equals that path and ARGS carries
# --output to the binary; otherwise the binary default equals LOG_DIR.

set +e
"$OUT_BIN" "${RUN_ARGS[@]}" 2>&1 | tee "$LOG_DIR/run.log"
RC=${PIPESTATUS[0]}
set -e
exit "$RC"
