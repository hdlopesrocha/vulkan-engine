#!/usr/bin/env bash
# Measurement sweep for the conservative ray-visibility rejection path.
#
# Runs fixed-camera headless benchmarks with the ray visibility map enabled at
# several VULKAN_VISIBILITY_EPSILON values plus a VULKAN_VISIBILITY=0 control,
# using an isolated working directory (symlinked bin entries and a copied
# pipeline cache, like scripts/bench_ray_visibility.sh). Each run records the
# [Bench] means, opt-in visibility counters, rejection reasons, validation /
# device-loss status and exit screenshot. Results are written to:
#   logs/ray_visibility_rejection/results.csv   one row per run
#   logs/ray_visibility_rejection/classes.csv   per-class ray counters
#   logs/ray_visibility_rejection/<case>/<eps>/ {run.log,frame.png}
#
# Usage: scripts/bench_ray_visibility_rejection.sh [case ...]
# Cases: opaque_lighting opaque_displacement transparent_visibility main
#   default cases: opaque_lighting opaque_displacement transparent_visibility
#   default epsilons: 0.000244140625 0.01 0.05 (+ visibility-off control)
#   epsilon 0 is available on request but is a stress mode (it disables the
#   weight cutoff and can make the transparent case exceed the GPU watchdog).
#
# Environment overrides:
#   VULKAN_REJECTION_CASES="main opaque_lighting"   select cases
#   VULKAN_REJECTION_EPSILONS="0 0.01"              select epsilon values
#   VULKAN_BENCH_FRAMES=24                          ready frames per run
#     (VULKAN_BENCH_EXIT_AFTER is also honored as the frame-count default)
#   VULKAN_REJECTION_TIMEOUT=2400                   per-run wall timeout, seconds
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${VULKAN_BENCH_FRAMES:-${VULKAN_BENCH_EXIT_AFTER:-16}}"
TIMEOUT="${VULKAN_REJECTION_TIMEOUT:-2400}"
OUT="logs/ray_visibility_rejection"
RESULTS_CSV="${OUT}/results.csv"
CLASSES_CSV="${OUT}/classes.csv"
VALIDATION_RE='Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost|context is lost'

if [ ! -x bin/app ]; then
    echo "FAIL: bin/app missing or not executable — build with 'make -j8 debug' first" >&2
    exit 1
fi
if ! [[ "$FRAMES" =~ ^[0-9]+$ ]] || [ "$FRAMES" -eq 0 ]; then
    echo "FAIL: frame count '${FRAMES}' must be a positive integer" >&2
    exit 1
fi
if ! [[ "$TIMEOUT" =~ ^[0-9]+$ ]] || [ "$TIMEOUT" -eq 0 ]; then
    echo "FAIL: timeout '${TIMEOUT}' must be a positive integer" >&2
    exit 1
fi

if [ "$#" -gt 0 ]; then
    CASES_STR="$*"
else
    CASES_STR="${VULKAN_REJECTION_CASES:-opaque_lighting opaque_displacement transparent_visibility}"
fi
EPS_STR="${VULKAN_REJECTION_EPSILONS:-0.000244140625 0.01 0.05}"

# Allow comma-separated overrides too; values themselves contain no commas.
CASES_STR="${CASES_STR//,/ }"
EPS_STR="${EPS_STR//,/ }"
read -r -a cases <<< "$CASES_STR"
read -r -a epsilons <<< "$EPS_STR"
if [ "${#cases[@]}" -eq 0 ]; then
    echo "FAIL: no cases selected (VULKAN_REJECTION_CASES is empty)" >&2
    exit 2
fi
if [ "${#epsilons[@]}" -eq 0 ]; then
    echo "FAIL: no epsilon values selected (VULKAN_REJECTION_EPSILONS is empty)" >&2
    exit 2
fi
for eps in "${epsilons[@]}"; do
    if ! [[ "$eps" =~ ^[0-9]+([.][0-9]+)?([eE][+-]?[0-9]+)?$ ]] || \
       ! awk -v v="$eps" 'BEGIN { exit !(v >= 0.0 && v <= 0.1) }'; then
        echo "FAIL: invalid VULKAN_VISIBILITY_EPSILON '${eps}' (expected 0..0.1)" >&2
        exit 2
    fi
done
for c in "${cases[@]}"; do
    case "$c" in
        opaque_lighting|opaque_displacement|transparent_visibility|main) ;;
        *)
            echo "FAIL: unknown case '${c}' (expected opaque_lighting, opaque_displacement, transparent_visibility, main)" >&2
            exit 2
            ;;
    esac
done

mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"

# Isolated CWD derived from scripts/bench_ray_visibility.sh: symlink the bin
# entries (so assets/shaders resolve), skip the old exit screenshot, and copy
# the pipeline cache rather than mutating bin/pipeline_cache.bin.
RUN_CWD="/tmp/opencode/vulkan-ray-visibility-rejection-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

RESULT_HEADER="case,epsilon,visibility,frames,gpu_ms,post_ms,sky_ms,cpu_update_ms,cpu_record_ms,traversal_ms,solid_ms,generated,rejected,entered,terminated_early,steps,tests,opacity_updates,reject_weight,reject_state,diff_mean,diff_differing_pct,diff_max,validation,log,screenshot"
CLASSES_HEADER="case,epsilon,class,generated,rejected,entered,terminated_early,steps"
printf '%s\n' "$RESULT_HEADER" > "$RESULTS_CSV"
printf '%s\n' "$CLASSES_HEADER" > "$CLASSES_CSV"

# run_one <case> <epsilon-label> <visibility> <baseline-png-or-empty> -- <env...>
run_one() {
    local case_name="$1" eps_label="$2" visibility="$3" baseline_png="$4"
    shift 4
    local tag
    if [ "$eps_label" = "off" ]; then
        tag="off"
    else
        tag="eps_${eps_label}"
    fi
    local dir="${OUT_ABS}/${case_name}/${tag}"
    mkdir -p "$dir"
    local log="${dir}/run.log"
    local frame="${dir}/frame.png"
    local log_rel="${OUT}/${case_name}/${tag}/run.log"
    local frame_rel="${OUT}/${case_name}/${tag}/frame.png"
    local compare_to="$baseline_png"
    if [ -z "$compare_to" ]; then
        compare_to="$frame"
    fi

    echo "=== ${case_name} epsilon=${eps_label} visibility=${visibility} ==="
    rm -f "${RUN_CWD}/screenshot.png" "$frame"

    local status=0
    (
        cd "$RUN_CWD"
        timeout -k 10 "$TIMEOUT" env \
            -u VULKAN_VISIBILITY_MAP \
            -u VULKAN_VISIBILITY_EPSILON \
            VULKAN_HIDE_UI=1 \
            VULKAN_NO_VEG=1 \
            VULKAN_CAMERA_PATH=static \
            VULKAN_BENCH_REPORT=1 \
            VULKAN_VISIBILITY_STATS=1 \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            "$@" \
            VULKAN_VISIBILITY="${visibility}" \
            ./app > "${log}" 2>&1
    ) || status=$?

    case "$status" in
        124|137|143)
            if [ -s "$log" ] && grep -q '\[SingleInstance\] another instance' "$log"; then
                echo "FAIL: ${case_name}/${eps_label} timed out after ${TIMEOUT}s while waiting on the single-instance flock (see ${log_rel})" >&2
            else
                echo "FAIL: ${case_name}/${eps_label} timed out or was killed (status ${status}) after ${TIMEOUT}s (see ${log_rel})" >&2
            fi
            exit 1
            ;;
    esac
    if [ "$status" -ne 0 ]; then
        if [ -s "$log" ] && grep -nE "$VALIDATION_RE" "$log" >/dev/null; then
            echo "FAIL: validation error/device loss in ${case_name}/${eps_label} (exit status ${status}; see ${log_rel})" >&2
            grep -nE "$VALIDATION_RE" "$log" | head -20 >&2 || true
        else
            echo "FAIL: ${case_name}/${eps_label} exited with status ${status} (see ${log_rel})" >&2
            tail -40 "$log" >&2 || true
        fi
        exit 1
    fi
    if [ ! -s "$log" ]; then
        echo "FAIL: ${case_name}/${eps_label} produced no/empty log at ${log_rel}" >&2
        exit 1
    fi
    if grep -nE "$VALIDATION_RE" "$log" >/dev/null; then
        echo "FAIL: validation error/device loss in ${case_name}/${eps_label} (see ${log_rel})" >&2
        grep -nE "$VALIDATION_RE" "$log" | head -20 >&2 || true
        exit 1
    fi
    if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
        echo "FAIL: ${case_name}/${eps_label} produced no screenshot (see ${log_rel})" >&2
        exit 1
    fi
    if ! cp -f "${RUN_CWD}/screenshot.png" "$frame"; then
        echo "FAIL: could not save screenshot for ${case_name}/${eps_label}" >&2
        exit 1
    fi

    local diff_line
    if ! diff_line=$(python3 scripts/png_diff.py "$frame" "$compare_to" 2>&1); then
        echo "FAIL: png_diff failed for ${case_name}/${eps_label}: ${diff_line}" >&2
        exit 1
    fi
    echo "  diff vs control: ${diff_line}"

    python3 - \
        "$case_name" "$eps_label" "$visibility" "$log" "$log_rel" "$frame_rel" \
        "$RESULTS_CSV" "$CLASSES_CSV" "$diff_line" <<'PY'
import csv
import re
import sys

(case_name, eps_label, visibility_text, log_path, log_rel, frame_rel,
 results_csv, classes_csv, diff_line) = sys.argv[1:10]
visibility = int(visibility_text)

with open(log_path, "r", encoding="utf-8", errors="replace") as handle:
    lines = handle.read().splitlines()

def parse_kv(text):
    return {
        match.group(1): match.group(2)
        for match in re.finditer(r"([A-Za-z_][A-Za-z0-9_]*)=([^\s]+)", text)
    }

# [Bench] frames=... gpu=... post=... sky=... cpu_update=... cpu_record=...
bench = None
bench_kv = {}
for line in lines:
    match = re.match(r"^\[Bench\] frames=([^\s]+)\s+(.*)$", line)
    if match:
        bench = line
        bench_kv = parse_kv(line[len("[Bench] "):])
        bench_kv["frames"] = match.group(1)
if bench is None:
    print(f"warning: {case_name}/{eps_label}: [Bench] summary line missing",
          file=sys.stderr)

stats_prefix = "[OctreeRaymarchRenderer] visibility stats:"
totals_prefix = "[OctreeRaymarchRenderer] visibility totals:"
class_prefix = "[OctreeRaymarchRenderer] visibility class="
stats_line = None
totals_line = None
class_lines = []
for line in lines:
    if line.startswith(stats_prefix):
        stats_line = line
    elif line.startswith(totals_prefix):
        totals_line = line
    elif line.startswith(class_prefix):
        class_lines.append(line)

stats_kv = parse_kv(stats_line[len(stats_prefix):]) if stats_line else {}
totals_kv = parse_kv(totals_line[len(totals_prefix):]) if totals_line else {}

if visibility != 0:
    if stats_line is None:
        print(f"warning: {case_name}/{eps_label}: visibility stats line missing",
              file=sys.stderr)
    if totals_line is None:
        print(f"warning: {case_name}/{eps_label}: visibility totals line missing",
              file=sys.stderr)
if stats_line is not None:
    for key in ("rejectWeight", "rejectState"):
        if key not in stats_kv:
            print(f"warning: {case_name}/{eps_label}: optional counter "
                  f"{key} missing from visibility stats", file=sys.stderr)

classes = []
for line in class_lines:
    rest = line[len(class_prefix):]
    match = re.match(r"^(\S+)[ \t]+(.*)$", rest)
    if not match:
        print(f"warning: {case_name}/{eps_label}: malformed visibility class "
              f"line: {line}", file=sys.stderr)
        continue
    class_name = match.group(1)
    kv = parse_kv(match.group(2))
    classes.append((class_name, kv))

diff_match = re.search(
    r"pixels=(\d+)x(\d+)\s+mean=([0-9.]+)\s+differing=([0-9.]+)\s+max=(\d+)",
    diff_line)
if not diff_match:
    print(f"FAIL: unexpected png_diff output: {diff_line}", file=sys.stderr)
    sys.exit(1)

def get(mapping, key):
    return mapping.get(key, "")

row = [
    case_name,
    eps_label,
    visibility_text,
    get(bench_kv, "frames"),
    get(bench_kv, "gpu"),
    get(bench_kv, "post"),
    get(bench_kv, "sky"),
    get(bench_kv, "cpu_update"),
    get(bench_kv, "cpu_record"),
    get(bench_kv, "traversal"),
    get(bench_kv, "solid"),
    get(totals_kv, "generated"),
    get(totals_kv, "rejected"),
    get(totals_kv, "entered"),
    get(totals_kv, "terminatedEarly"),
    get(totals_kv, "steps"),
    get(stats_kv, "tests"),
    get(stats_kv, "opacityUpdates"),
    get(stats_kv, "rejectWeight"),
    get(stats_kv, "rejectState"),
    diff_match.group(3),
    diff_match.group(4),
    diff_match.group(5),
    "ok",
    log_rel,
    frame_rel,
]
with open(results_csv, "a", newline="", encoding="utf-8") as handle:
    csv.writer(handle, lineterminator="\n").writerow(row)

with open(classes_csv, "a", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle, lineterminator="\n")
    for class_name, kv in classes:
        writer.writerow([
            case_name,
            eps_label,
            class_name,
            get(kv, "generated"),
            get(kv, "rejected"),
            get(kv, "entered"),
            get(kv, "terminatedEarly"),
            get(kv, "steps"),
        ])
PY
}

for case_name in "${cases[@]}"; do
    case_args=()
    case "$case_name" in
        opaque_lighting)
            case_args=(VULKAN_LIGHTING_TEST=1 VULKAN_SHADOWS=1)
            ;;
        opaque_displacement)
            case_args=(VULKAN_DISPLACEMENT_TEST=1)
            ;;
        transparent_visibility)
            case_args=(VULKAN_VISIBILITY_TEST=1)
            ;;
        main)
            case_args=(VULKAN_MAIN_SCENE=1 VULKAN_NO_TREES=1 VULKAN_DIFFUSE_GI=1 VULKAN_GRAPHICS_QUALITY=maximum)
            ;;
    esac

    echo "######## case: ${case_name} ########"
    # Baseline first so every epsilon run can be compared against it.
    run_one "$case_name" "off" "0" "" "${case_args[@]}"
    control_png="${OUT_ABS}/${case_name}/off/frame.png"
    for eps in "${epsilons[@]}"; do
        run_one "$case_name" "$eps" "1" "$control_png" \
            "${case_args[@]}" "VULKAN_VISIBILITY_EPSILON=${eps}"
    done
done

python3 - "$RESULTS_CSV" <<'PY'
import csv
import sys

with open(sys.argv[1], newline="", encoding="utf-8") as handle:
    rows = list(csv.DictReader(handle))

def show(row, key):
    if key == "accepted":
        value = row.get("entered", "")
    else:
        value = row.get(key, "")
    return value if value not in (None, "") else "n/a"

headers = [
    ("case", "case"),
    ("epsilon", "epsilon"),
    ("gpu_ms", "gpu_ms"),
    ("rejected", "rejected"),
    ("accepted", "accepted"),
    ("steps", "steps"),
    ("reject_w", "reject_weight"),
    ("reject_s", "reject_state"),
    ("diff_mean", "diff_mean"),
]
table = [[show(row, key) for _, key in headers] for row in rows]
widths = [len(title) for title, _ in headers]
for line in table:
    for index, value in enumerate(line):
        widths[index] = max(widths[index], len(value))
print()
print("Summary (pixel diff is mean abs channel diff vs VULKAN_VISIBILITY=0 control):")
print("  ".join(title.ljust(widths[index]) for index, (title, _) in enumerate(headers)))
print("  ".join("-" * widths[index] for index in range(len(headers))))
for line in table:
    print("  ".join(value.ljust(widths[index]) for index, value in enumerate(line)))
PY

echo
echo "ok: rejection sweep complete"
echo "  results: ${RESULTS_CSV}"
echo "  classes: ${CLASSES_CSV}"
echo "  logs/frames: ${OUT}/<case>/<epsilon-or-off>/"
