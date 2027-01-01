#!/usr/bin/env bash
# CPU-only standalone benchmark/correctness runner for Morton-coherent ray
# batching feasibility prototype (Task M2 facility, optimized in M3/M4/M5/M6).
# No Vulkan/GPU/app/renderer dependency.
# Default invocation runs the manageable smoke matrix; pass --full for the
# explicit full matrix, --representative for the 1M-ray representative matrix,
# --correctness for the automated correctness suite only. Evidence defaults to
# the M6 directory so existing M2/M3/M4/M5 evidence is never overwritten.
set -euo pipefail
cd "$(dirname "$0")/.."

MODE_DEFAULT="--smoke"
HAS_MODE=0
LOG_DIR="logs/morton-coherent-ray-batching/m6-cpu-payload-gather-refinement/runner-default"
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

BASELINE="${MORTON_RAY_BATCHING_BASELINE_COMMIT:-d7ba87ab03ef7a268aa0a639da1fce7dcbbfc15d}"
SOURCE_REV="${MORTON_RAY_BATCHING_SOURCE_REVISION:-$(git rev-parse HEAD 2>/dev/null || echo unknown)}"
if [ -z "${MORTON_RAY_BATCHING_SOURCE_REVISION:-}" ] && ! git diff --quiet 2>/dev/null; then
    SOURCE_REV="${SOURCE_REV}-dirty"
fi
FLAGS_STR="${FLAGS[*]}"

capture_env() {
    local phase="$1"
    echo "date_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "phase=$phase"
    echo "baseline_commit=$BASELINE"
    echo "source_revision=$SOURCE_REV"
    echo "git_branch=$(git branch --show-current 2>/dev/null || true)"
    echo "os=$(grep PRETTY_NAME /etc/os-release 2>/dev/null || true)"
    echo "kernel=$(uname -a)"
    echo "cpu=$(grep -m1 'model name' /proc/cpuinfo 2>/dev/null || true)"
    echo "logical_cpus=$(nproc 2>/dev/null || true)"
    echo "governor=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)"
    echo "frequencies_khz=$(for c in /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq; do [ -r "$c" ] && printf '%s:%s ' "$(basename "$(dirname "$(dirname "$c")")")" "$(cat "$c" 2>/dev/null)"; done)"
    echo "loadavg=$(cat /proc/loadavg 2>/dev/null || echo unknown)"
    echo "affinity=$(taskset -pc $$ 2>/dev/null || true)"
    echo "compiler=$(g++ --version | head -1)"
    echo "build_flags=$FLAGS_STR"
    echo "sanitize=${MORTON_RAY_BATCHING_SANITIZE:-0}"
    echo "binary=$OUT_BIN"
}
capture_env start > "$LOG_DIR/environment_start.txt"
{
    echo "# M6 Morton-coherent ray batching CPU feasibility/optimization environment"
    cat "$LOG_DIR/environment_start.txt"
} > "$LOG_DIR/environment.txt"

echo "[m6] compiling tests/morton_ray_batching_bench.cpp"
g++ "${FLAGS[@]}" -I. -Ithird_party \
    tests/morton_ray_batching_bench.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    -o "$OUT_BIN" 2>&1 | tee "$LOG_DIR/compile.log"
test "${PIPESTATUS[0]}" -eq 0

RUN_ARGS=("${ARGS[@]}")
if [ "$HAS_MODE" -eq 0 ]; then
    RUN_ARGS+=("$MODE_DEFAULT")
fi
# Common flags supported by both the unmodified M2 baseline binary and M3.
RUN_ARGS+=(--baseline-commit "$BASELINE" --build-flags "$FLAGS_STR"
    --source-revision "$SOURCE_REV"
    --protocol-tag "${MORTON_RAY_BATCHING_PROTOCOL_TAG:-runner-default}")
# Extra M3 metadata flags; only passed when the binary is the candidate (the
# controlled M2/M3 orchestrator invokes binaries directly for strict fairness).
set +e
"$OUT_BIN" "${RUN_ARGS[@]}" 2>&1 | tee "$LOG_DIR/run.log"
RC=${PIPESTATUS[0]}
set -e
capture_env end > "$LOG_DIR/environment_end.txt"
{
    echo
    echo "=== environment_end ==="
    cat "$LOG_DIR/environment_end.txt"
} >> "$LOG_DIR/environment.txt"
exit "$RC"
