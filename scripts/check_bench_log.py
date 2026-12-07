#!/usr/bin/env python3
"""Check a headless benchmark log for the T9 frame-count and spread problems.

VULKAN_BENCH_EXIT_AFTER=N asks the app for N post-load frames; the run prints
`[Bench] capture frame reached (N ready frames)` when it requests the exit and
`[Bench] frames=M ...` at shutdown. The current engine reports M = N + 1
(issue T9 in docs/renderdoc/iteration4_plan.md; the plan records which frame is
counted twice).

This tool:

* compares M with the request, taken from (in priority order) --requested, the
  run's own capture echo, or the built-in table of iteration-4 evidence runs;
* reports min/median/p95 GPU time from the `[gpu] total=...` lines. Those lines
  are throttled (every 32nd frame, only above 40 ms), so they are a slow-frame
  sample, not the full ready-frame set; the `[Bench]` mean remains the average
  over every counted frame;
* reports the `[Bench]` gpu/update/record median and p95 when the log was made
  with the T9 engine fix (finished runs), and the `cpu_record` sub-timer means
  when present. Logs recorded before the fix simply omit those keys.

Exit status: 0 = every check passed, 1 = a mismatch/incomplete log, 2 = usage.
The tool only reads logs; it never runs the app or changes the engine.

Usage:
    scripts/check_bench_log.py logs/perf/iteration4/main_default.log
    scripts/check_bench_log.py --requested 128 logs/perf/iteration4/main_cork.log
    scripts/check_bench_log.py --allow-extra 1 logs/perf/iteration4/*.log
"""
import argparse
import math
import os
import re
import sys

# VULKAN_BENCH_EXIT_AFTER values of the iteration-4 evidence runs, keyed by the
# log file stem (logs/perf/iteration4/<stem>.log). Keep in sync when a case is
# re-run with a different frame count; --requested overrides it, and a log's own
# capture echo wins over this table.
KNOWN_REQUESTS = {
    "main_default": 128,
    "main_default_noval": 128,
    "main_noshadows": 128,
    "main_notrees": 128,
    "main_repeat": 128,
    "main_cork": 64,
    "main_lod": 16,
    "main_octree": 16,
    "test_default": 64,
    "test_noshadows": 64,
    "test_lod": 16,
    "callgrind_test": 64,
    "lisbon_default": 32,
    "lisbon_notrees": 32,
    "lisbon_noshadows": 24,
    "lisbon_norefl": 24,
    "madeira_default": 32,
    "madeira_notrees": 32,
    "madeira_norefl": 24,
    "cork_overdraw": 32,
    "cork_march_heat": 16,
}

BENCH_RE = re.compile(r"\[Bench\] frames=(\d+)\b(.*)")
ECHO_RE = re.compile(r"\[Bench\] capture frame reached \((\d+) ready frames\)")
GPU_RE = re.compile(r"\[gpu\]")
KV_RE = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)=([-+0-9.eE]+)")


def percentile(values, p):
    """Linear-interpolation percentile (type 7, same as numpy's default)."""
    ordered = sorted(values)
    if not ordered:
        return None
    if len(ordered) == 1:
        return ordered[0]
    rank = (len(ordered) - 1) * (p / 100.0)
    low = math.floor(rank)
    high = math.ceil(rank)
    if low == high:
        return ordered[int(rank)]
    return ordered[low] + (ordered[high] - ordered[low]) * (rank - low)


def fmt_ms(value):
    return "n/a" if value is None else f"{value:.3f} ms"


def parse_log(path):
    """Return the last bench line, the capture echo and the [gpu] samples."""
    bench_count = None
    bench_kv = {}
    echo = None
    gpu_totals = []
    gpu_lines = 0
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            match = ECHO_RE.search(line)
            if match:
                echo = int(match.group(1))
                continue
            match = BENCH_RE.search(line)
            if match:
                bench_count = int(match.group(1))
                bench_kv = {
                    key: float(value) for key, value in KV_RE.findall(match.group(0))
                }
                continue
            if GPU_RE.search(line):
                gpu_lines += 1
                fields = dict(KV_RE.findall(line))
                try:
                    gpu_totals.append(float(fields["total"]))
                except (KeyError, ValueError):
                    continue
    return {
        "path": path,
        "counted": bench_count,
        "bench": bench_kv,
        "echo": echo,
        "gpu": gpu_totals,
        "gpu_lines": gpu_lines,
    }


def resolve_request(result, args):
    """Return (requested, source) from --requested, the echo, or the table."""
    if args.requested is not None:
        return args.requested, "--requested"
    if result["echo"] is not None:
        return result["echo"], "capture echo"
    stem = os.path.splitext(os.path.basename(result["path"]))[0]
    if stem in KNOWN_REQUESTS:
        return KNOWN_REQUESTS[stem], "built-in table"
    return None, None


def report(result, args):
    """Print one log's findings; return "ok", "skip" or "fail"."""
    path = result["path"]
    counted = result["counted"]
    requested, source = resolve_request(result, args)
    failed = False
    skipped = False

    print(path)

    if requested is None:
        print("  request: unknown (pass --requested N); frame-count check skipped")
        skipped = counted is not None
    elif counted is None:
        print(f"  request: {requested} ({source}); counted: missing -> FLAG")
        failed = True
    else:
        delta = counted - requested
        if 0 <= delta <= args.allow_extra:
            note = ""
            if delta:
                note = f" (+{delta}, allowed by --allow-extra {args.allow_extra})"
            print(f"  request: {requested} ({source}); counted: {counted}{note} -> OK")
        elif delta == 1 and requested > 0:
            print(
                f"  request: {requested} ({source}); counted: {counted} "
                f"-> MISMATCH +1 (known pre-T9 engine off-by-one; re-record "
                f"with the fixed engine, or pass --allow-extra 1)"
            )
            failed = True
        elif delta < 0:
            print(
                f"  request: {requested} ({source}); counted: {counted} "
                f"-> SHORT {delta} (run ended before the requested ready frames)"
            )
            failed = True
        else:
            print(
                f"  request: {requested} ({source}); counted: {counted} "
                f"-> MISMATCH {delta:+d}"
            )
            failed = True

    if counted is None:
        print(
            "  bench:   no `[Bench] frames=N` line "
            "(VULKAN_BENCH_REPORT=1 off, or the run aborted)"
        )
        failed = True
    else:
        mean = result["bench"].get("gpu")
        print(f"  bench:   [Bench] frames={counted} gpu mean={fmt_ms(mean)}")
        # T9 tail metrics: present only in logs made with the engine fix.
        tail = []
        for key in ("gpu", "cpu_update", "cpu_record"):
            median = result["bench"].get(f"{key}_median")
            p95 = result["bench"].get(f"{key}_p95")
            if median is not None and p95 is not None:
                tail.append(f"{key} median={fmt_ms(median)} p95={fmt_ms(p95)}")
        if tail:
            print("  tail:    " + "; ".join(tail))
        else:
            print(
                "  tail:    no median/p95 keys "
                "(log recorded before the T9 engine fix)"
            )
        # T6 cpu_record sub-timers, only when the log carries them.
        sub = []
        for key, label in (
            ("cpu_record_cull", "cull"),
            ("cpu_record_ubo", "ubo"),
            ("cpu_record_desc", "desc"),
            ("cpu_record_barrier", "barrier"),
        ):
            value = result["bench"].get(key)
            if value is not None:
                sub.append(f"{label}={fmt_ms(value)}")
        if sub:
            print("  record:  " + " ".join(sub))

    gpu = result["gpu"]
    if not gpu:
        print(
            "  gpu:     no `[gpu]` lines "
            "(every frame stayed under the 40 ms throttle, or profiling is off)"
        )
    else:
        print(
            f"  gpu:     n={len(gpu)} min={fmt_ms(min(gpu))} "
            f"median={fmt_ms(percentile(gpu, 50))} p95={fmt_ms(percentile(gpu, 95))} "
            f"max={fmt_ms(max(gpu))}"
        )
        print(
            f"           ({result['gpu_lines']} throttled line(s): every 32nd frame, only > 40 ms; "
            "not the full ready-frame distribution)"
        )

    return "fail" if failed else ("skip" if skipped else "ok")


def main(argv):
    parser = argparse.ArgumentParser(
        description="Check [Bench] frame counts (T9) and report [gpu] min/median/p95.",
        epilog=(
            "median/p95 use linear interpolation over the throttled [gpu] samples; "
            "the [Bench] mean is the average over every counted ready frame."
        ),
    )
    parser.add_argument("logs", nargs="+", metavar="LOG", help="run log(s) to check")
    parser.add_argument(
        "--requested",
        type=int,
        metavar="N",
        help="VULKAN_BENCH_EXIT_AFTER the log was run with; overrides the echo and table",
    )
    parser.add_argument(
        "--allow-extra",
        type=int,
        default=0,
        metavar="K",
        help="accept counted == requested + K (use 1 for logs made before the T9 fix)",
    )
    args = parser.parse_args(argv)
    if args.requested is not None and args.requested < 0:
        parser.error("--requested must be >= 0")
    if args.allow_extra < 0:
        parser.error("--allow-extra must be >= 0")

    failed = 0
    skipped = 0
    for index, path in enumerate(args.logs):
        if index:
            print()
        try:
            result = parse_log(path)
        except OSError as error:
            print(f"{path}\n  error: {error}")
            failed += 1
            continue
        status = report(result, args)
        if status == "fail":
            failed += 1
        elif status == "skip":
            skipped += 1

    total = len(args.logs)
    print()
    if failed:
        print(f"{failed}/{total} log(s) flagged (see T9 in docs/renderdoc/iteration4_plan.md)")
        return 1
    if skipped:
        print(
            f"{total} log(s) checked, no mismatches "
            f"({skipped} frame-count check(s) skipped: no requested value)"
        )
        return 0
    print(f"{total} log(s) checked, all frame counts match")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
