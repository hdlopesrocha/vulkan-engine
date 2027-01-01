#!/usr/bin/env python3
"""Controlled M2-vs-M3 CPU benchmark orchestrator for Morton ray batching.

Runs the unmodified M2 baseline binary and the optimized M3 candidate binary
under a preregistered, pinned-CPU, interleaved schedule on the same host.
Evidence-only helper: CPU timings are algorithmic locality measurements, never
GPU cache/traversal/frame-time claims.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

GPU_SCHEMA = "m3-cpu-optimization-v1"


def utc_now() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def read_text(path: str, default: str = "unknown") -> str:
    try:
        return Path(path).read_text().strip()
    except OSError:
        return default


def per_cpu_busy_snapshot() -> dict[int, tuple[int, int]]:
    out: dict[int, tuple[int, int]] = {}
    try:
        for line in Path("/proc/stat").read_text().splitlines():
            if not line.startswith("cpu"):
                continue
            parts = line.split()
            if len(parts) < 5 or not parts[0][3:].isdigit():
                continue
            cpu = int(parts[0][3:])
            vals = [int(x) for x in parts[1:]]
            idle = vals[3] + (vals[4] if len(vals) > 4 else 0)
            out[cpu] = (idle, sum(vals))
    except OSError:
        pass
    return out


def choose_cpu(sample_seconds: float = 2.0) -> tuple[int, dict]:
    before = per_cpu_busy_snapshot()
    time.sleep(sample_seconds)
    after = per_cpu_busy_snapshot()
    util: dict[int, float] = {}
    for cpu in sorted(before.keys() & after.keys()):
        di = after[cpu][0] - before[cpu][0]
        dt = after[cpu][1] - before[cpu][1]
        util[cpu] = 0.0 if dt <= 0 else 100.0 * (1.0 - di / dt)
    if not util:
        return 0, {"per_cpu_busy_percent": {}, "selection": "fallback_cpu0"}
    chosen = min(util, key=lambda c: (util[c], c))
    return chosen, {
        "per_cpu_busy_percent": {str(k): round(v, 2) for k, v in sorted(util.items())},
        "selection": "lowest_observed_busy_over_2s_sample",
        "sample_seconds": sample_seconds,
    }


def host_snapshot(cpu: int) -> dict:
    base = Path(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq")
    return {
        "timestamp_utc": utc_now(),
        "loadavg": read_text("/proc/loadavg"),
        "governor": read_text(str(base / "scaling_governor")),
        "frequency_khz": read_text(str(base / "scaling_cur_freq")),
        "target_cpu": cpu,
        "cpu_busy_snapshot": per_cpu_busy_snapshot(),
    }


def cpu_busy_delta(before: dict[int, tuple[int, int]], after: dict[int, tuple[int, int]], cpu: int) -> float | None:
    if cpu not in before or cpu not in after:
        return None
    di = after[cpu][0] - before[cpu][0]
    dt = after[cpu][1] - before[cpu][1]
    if dt <= 0:
        return None
    return round(100.0 * (1.0 - di / dt), 2)


def build_principal_workloads() -> list[dict]:
    w: list[dict] = []
    for payload in (0, 96):
        for name in ("mixed", "secondary_coherent", "secondary_divergent",
                     "multi_root_prefix"):
            for count in (1_000_000, 4_000_000):
                w.append({
                    "name": name,
                    "count": count,
                    "rays_override": count,
                    "payload_bytes": payload,
                })
        w.append({
            "name": "primary_coherent_1280x720",
            "count": 921_600,
            "rays_override": None,
            "payload_bytes": payload,
        })
    return w


def workload_key(w: dict) -> str:
    return f"{w['name']}:{w['count']}:p{w['payload_bytes']}"


def make_task(binary_label: str, phase: str, workload: dict, launch_index: int | None,
              warmup: int, repeats: int, args: argparse.Namespace,
              schedule_index: int) -> dict:
    tag = f"m3-{phase}"
    if launch_index is not None:
        tag += f"-launch{launch_index}"
    return {
        "schedule_index": schedule_index,
        "phase": phase,
        "launch_index": launch_index,
        "binary": binary_label,
        "protocol_tag": tag,
        "workload": workload,
        "warmup": warmup,
        "repeats": repeats,
    }


def build_schedule(args: argparse.Namespace) -> list[dict]:
    tasks: list[dict] = []
    principal_workloads = build_principal_workloads()
    rng = random.Random(args.schedule_seed)
    order = list(range(len(principal_workloads)))
    rng.shuffle(order)
    idx = 0
    for pair_pos, wi in enumerate(order):
        w = principal_workloads[wi]
        first = "baseline" if pair_pos % 2 == 0 else "candidate"
        second = "candidate" if first == "baseline" else "baseline"
        for label in (first, second):
            tasks.append(make_task(label, "principal", w, None,
                                   args.principal_warmup, args.principal_repeats,
                                   args, idx))
            idx += 1
    # Scaling replication: five independent process launches per binary for
    # mixed 1M/4M at payload 0, each with 2 warmups and 1 measured sample.
    for launch in range(args.scaling_launches):
        for ci, count in enumerate((1_000_000, 4_000_000)):
            w = {
                "name": "mixed",
                "count": count,
                "rays_override": count,
                "payload_bytes": 0,
            }
            first = "baseline" if (launch + ci) % 2 == 0 else "candidate"
            second = "candidate" if first == "baseline" else "baseline"
            for label in (first, second):
                tasks.append(make_task(label, "scaling", w, launch,
                                       args.scaling_warmup, args.scaling_repeats,
                                       args, idx))
                idx += 1
    return tasks


def preregistration_text(args: argparse.Namespace, cpu: int, selection: dict,
                         baseline_sha: str, candidate_sha: str) -> str:
    workloads = build_principal_workloads()
    lines = [
        "M3 PREREGISTRATION (written before any benchmark process launch)",
        f"created_utc={utc_now()}",
        f"benchmark_version={GPU_SCHEMA}",
        f"generator_version=raygen-v1 (unchanged from M2)",
        f"baseline_revision={args.baseline_rev}",
        f"candidate_revision={args.candidate_rev}",
        f"baseline_binary={args.baseline_bin}",
        f"baseline_binary_sha256={baseline_sha}",
        f"candidate_binary={args.candidate_bin}",
        f"candidate_binary_sha256={candidate_sha}",
        f"build_flags={args.build_flags}",
        f"seed={args.seed}",
        f"max_memory_mb={args.max_memory_mb}",
        "",
        "AFFINITY POLICY",
        "A single logical CPU is selected before the matrix by a 2 s /proc/stat sample:",
        "lowest observed user+system busy percentage (tie: lowest CPU number), not assuming CPU0.",
        f"selected_cpu={cpu}",
        f"selection={json.dumps(selection, sort_keys=True)}",
        "All M2 and M3 launches use taskset -c <selected_cpu>; effective affinity, observed",
        "effective CPU, topology/sibling, governor, frequency and host load are recorded",
        "before/after every launch by the orchestrator and binary. No mid-run migration.",
        "Governor/frequency is never modified and no privilege is requested.",
        "",
        "PRINCIPAL MATRIX (interleaved M2/M3 pairs, deterministic shuffled workload order)",
        f"warmup={args.principal_warmup} (unmeasured) repeats={args.principal_repeats} (measured)",
        f"schedule_seed={args.schedule_seed}",
    ]
    for w in workloads:
        lines.append(f"  - {workload_key(w)}")
    lines += [
        "",
        "SCALING REPLICATION",
        f"dataset=mixed payload_bytes=0 counts=1000000,4000000; "
        f"{args.scaling_launches} independent process launches per binary; "
        f"warmup={args.scaling_warmup} repeats={args.scaling_repeats} per launch.",
        "",
        "EXCLUSION CRITERIA (pre-defined; no slow-timing exclusion)",
        "- A launch is excluded only on technical invalidity: non-zero exit, missing benchmark.json,",
        "  benchmark validation failure (passed != true), non-deterministic repeat, or effective",
        "  CPU/affinity mismatch versus selected pinned CPU.",
        "- Host load/busyness and dispersion are recorded and reported; no launch is discarded",
        "  merely because it is slow or noisy.",
        "",
        "GATE C FORMULA AND THRESHOLDS (unchanged threshold 5.0)",
        "- For every matched non-S0 workload/strategy with both 1M and 4M principal medians:",
        "  R_total = median_total(4M) / median_total(1M); require R_total <= 5.0.",
        "- Require every matched M3 4M strategy median total <= 1200 ms.",
        "- Require at least one M3 non-S0 1M configuration with median total <= 250 ms and",
        "  median non-sort preparation (keygen+classify+compact+reconstruct) <= 100 ms.",
        "- Gate C PASS requires all above plus same-host M2 baseline and M3 candidate evidence,",
        "  credible repetitions/conditions, no correctness/grouping/memory regression, and",
        "  technical validity of all launches.",
        "- Report R_total and stage ratios for EVERY applicable matched workload/strategy; do not",
        "  substitute a single favorable workload/run.",
        "- Noise rule: if host loadavg > 8 or >20% of principal M3 cases have within-launch IQR > 25%",
        "  of median, a threshold-passing result is reported only as PASS WITH LIMITATIONS.",
        "",
        "CORRECTNESS / GROUPING / MEMORY REGRESSION LIMITS",
        "- Gate A: full M2 correctness suite + M3 fast-path equivalence checks pass with zero failures",
        "  (normal and ASan/UBSan); every benchmark case validation/determinism PASS; canonical",
        "  Morton suite unchanged and passing.",
        "- Grouping: same deterministic datasets/seeds and strategies; all reported spatial/root/prefix/",
        "  direction/64-ray/synthetic-proxy metrics must match M2 or improve; any relative regression",
        "  > 1% on a designated spatial proxy is a failure requiring investigation. Order/result hashes",
        "  are recorded for comparison.",
        "- Memory Gate D: every M3 non-S0 case at >= 1M rays must stay <= 512 bytes/ray; actual",
        "  allocated/used buffers, RSS and peak HWM are reported; 8M request skipped explicitly before",
        "  allocation if its conservative estimate exceeds the default 1536 MiB budget.",
        "",
        "END OF PREREGISTRATION (immutable after first launch)",
        "",
    ]
    return "\n".join(lines)


def run_launch(task: dict, i: int, args: argparse.Namespace, cpu: int,
               out: Path) -> dict:
    w = task["workload"]
    label = task["binary"]
    binary = Path(args.baseline_bin if label == "baseline" else args.candidate_bin)
    run_dir = out / "runs" / task["phase"] / (
        f"launch{task['launch_index']:02d}_" if task["launch_index"] is not None else ""
    ) / f"{task['schedule_index']:03d}_{label}_{w['name']}_{w['count']}_p{w['payload_bytes']}"
    run_dir.mkdir(parents=True, exist_ok=True)
    # The M2 smoke dataset list does not include primary_coherent_1280x720;
    # use representative mode for the primary grid (same non-full strategy
    # list, fixed 1280x720 generation) so the launch never has zero cases.
    mode_flag = ("--representative"
                 if w["name"].startswith("primary_coherent_") else "--smoke")
    cmd = [
        "taskset", "-c", str(cpu), str(binary),
        mode_flag, "--datasets", w["name"],
        "--payload-bytes", str(w["payload_bytes"]),
        "--warmup", str(task["warmup"]),
        "--repeats", str(task["repeats"]),
        "--seed", str(args.seed),
        "--max-memory-mb", str(args.max_memory_mb),
        "--output", str(run_dir),
        "--baseline-commit", args.baseline_rev,
        "--build-flags", args.build_flags,
    ]
    if w.get("rays_override") is not None:
        cmd += ["--rays", str(w["rays_override"])]
    if label == "candidate":
        cmd += [
            "--source-revision", args.candidate_rev,
            "--protocol-tag", task["protocol_tag"],
        ]
    meta: dict = {
        "schedule_index": task["schedule_index"],
        "phase": task["phase"],
        "launch_index": task["launch_index"],
        "binary": label,
        "binary_path": str(binary),
        "binary_sha256": sha256_file(binary),
        "protocol_tag": task["protocol_tag"],
        "workload": w,
        "warmup": task["warmup"],
        "repeats": task["repeats"],
        "command": cmd,
        "run_dir": str(run_dir),
        "started_utc": utc_now(),
    }
    busy_before = per_cpu_busy_snapshot()
    meta["host_before"] = host_snapshot(cpu)
    t0 = time.monotonic()
    log_path = run_dir / "run.log"
    with open(log_path, "w") as logf:
        proc = subprocess.run(cmd, stdout=logf, stderr=subprocess.STDOUT,
                              check=False)
    elapsed = time.monotonic() - t0
    busy_after = per_cpu_busy_snapshot()
    meta["host_after"] = host_snapshot(cpu)
    meta["elapsed_wall_seconds"] = round(elapsed, 3)
    meta["exit_code"] = proc.returncode
    meta["log_path"] = str(log_path)
    meta["target_cpu_busy_percent_during_launch"] = cpu_busy_delta(
        busy_before, busy_after, cpu)
    bench_json = run_dir / "benchmark.json"
    meta["benchmark_json"] = str(bench_json)
    technical_ok = proc.returncode == 0 and bench_json.exists()
    if technical_ok:
        try:
            data = json.loads(bench_json.read_text())
            meta["benchmark_mode"] = data.get("mode")
            meta["source_revision_reported"] = data.get("source_revision")
            meta["baseline_commit_reported"] = data.get("baseline_commit")
            env = data.get("environment", {})
            if isinstance(env.get("start"), dict):
                meta["effective_cpu_start"] = env["start"].get("effective_cpu")
                meta["effective_cpu_end"] = env.get("end", {}).get("effective_cpu")
                meta["governor_reported_start"] = env["start"].get("governor")
                meta["governor_reported_end"] = env.get("end", {}).get("governor")
                meta["frequency_khz_start"] = env["start"].get("frequency_khz")
                meta["frequency_khz_end"] = env.get("end", {}).get("frequency_khz")
            else:
                # M2 baseline schema records the effective sched_getaffinity
                # set as a comma-separated string; a single CPU equals taskset.
                aff = str(env.get("affinity", ""))
                try:
                    aff_set = {int(x) for x in aff.split(",") if x.strip() != ""}
                except ValueError:
                    aff_set = set()
                eff = next(iter(aff_set)) if len(aff_set) == 1 else None
                meta["effective_cpu_start"] = eff
                meta["effective_cpu_end"] = eff
                meta["governor_reported_start"] = env.get("governor")
                meta["governor_reported_end"] = env.get("governor")
                meta["frequency_khz_start"] = "not_recorded_by_m2_schema"
                meta["frequency_khz_end"] = "not_recorded_by_m2_schema"
                meta["affinity_reported"] = aff
            cases = data.get("cases", [])
            meta["case_count"] = len(cases)
            if any(not c.get("validation", {}).get("passed", False) for c in cases):
                technical_ok = False
                meta["failure_reason"] = "validation_failure"
            elif any(not c.get("deterministic_repeats", False) for c in cases):
                technical_ok = False
                meta["failure_reason"] = "determinism_failure"
            elif meta.get("effective_cpu_start") != cpu or meta.get("effective_cpu_end") != cpu:
                technical_ok = False
                meta["failure_reason"] = "affinity_mismatch"
        except Exception as exc:  # noqa: BLE001
            technical_ok = False
            meta["failure_reason"] = f"json_error: {exc}"
    else:
        meta["failure_reason"] = "nonzero_exit_or_missing_json"
    meta["technical_valid"] = technical_ok
    meta["finished_utc"] = utc_now()
    (run_dir / "launch_meta.json").write_text(json.dumps(meta, indent=2) + "\n")
    return meta


def lscpu_summary() -> str:
    try:
        return subprocess.check_output(["lscpu"], text=True, stderr=subprocess.DEVNULL)
    except Exception:  # noqa: BLE001
        return "lscpu unavailable\n"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--baseline-bin", required=True)
    ap.add_argument("--candidate-bin", required=True)
    ap.add_argument("--baseline-rev", default="9ea590373eac28e66941c6eb00a4ccb36e302de9")
    ap.add_argument("--candidate-rev", required=True)
    ap.add_argument("--build-flags",
                    default="-std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter")
    ap.add_argument("--cpu", default="auto")
    ap.add_argument("--seed", type=int, default=20261231)
    ap.add_argument("--schedule-seed", type=int, default=20270101)
    ap.add_argument("--max-memory-mb", type=int, default=1536)
    ap.add_argument("--principal-warmup", type=int, default=2)
    ap.add_argument("--principal-repeats", type=int, default=9)
    ap.add_argument("--scaling-launches", type=int, default=5)
    ap.add_argument("--scaling-warmup", type=int, default=2)
    ap.add_argument("--scaling-repeats", type=int, default=1)
    ap.add_argument("--write-prereg-only", action="store_true")
    ap.add_argument("--require-existing-prereg", action="store_true")
    args = ap.parse_args()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    baseline_sha = sha256_file(Path(args.baseline_bin))
    candidate_sha = sha256_file(Path(args.candidate_bin))
    sel_path = out / "cpu_selection.json"
    if sel_path.exists():
        selection = json.loads(sel_path.read_text())
        cpu = int(selection["selected_cpu"])
    else:
        if args.cpu == "auto":
            cpu, selection = choose_cpu()
        else:
            cpu = int(args.cpu)
            selection = {"selection": "explicit_cpu", "selected_cpu": cpu}
        selection["selected_cpu"] = cpu
        sel_path.write_text(json.dumps(selection, indent=2) + "\n")

    prereg_path = out / "m3-preregistration.txt"
    if args.require_existing_prereg:
        if not prereg_path.exists():
            print("missing existing preregistration", file=sys.stderr)
            return 2
    else:
        if prereg_path.exists():
            print("refusing to overwrite existing preregistration", file=sys.stderr)
            return 2
        prereg_path.write_text(preregistration_text(
            args, cpu, selection, baseline_sha, candidate_sha))
    if args.write_prereg_only:
        print(f"preregistration written: {prereg_path}")
        return 0

    schedule = build_schedule(args)
    (out / "schedule.json").write_text(json.dumps({
        "schema_version": GPU_SCHEMA,
        "created_utc": utc_now(),
        "selected_cpu": cpu,
        "schedule_seed": args.schedule_seed,
        "tasks": schedule,
    }, indent=2) + "\n")
    environment = {
        "schema_version": GPU_SCHEMA,
        "created_utc": utc_now(),
        "baseline_rev": args.baseline_rev,
        "candidate_rev": args.candidate_rev,
        "baseline_bin": args.baseline_bin,
        "baseline_bin_sha256": baseline_sha,
        "candidate_bin": args.candidate_bin,
        "candidate_bin_sha256": candidate_sha,
        "build_flags": args.build_flags,
        "compiler": subprocess.check_output(["g++", "--version"], text=True).splitlines()[0],
        "kernel": read_text("/proc/version"),
        "os": read_text("/etc/os-release").splitlines()[0] if Path("/etc/os-release").exists() else "unknown",
        "lscpu": lscpu_summary(),
        "cpu_selection": selection,
        "governor_before": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_governor"),
        "frequency_khz_before": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_cur_freq"),
        "loadavg_before": read_text("/proc/loadavg"),
        "notes": [
            "CPU-only algorithmic prototype benchmark; no GPU claims.",
            "M2 baseline binary built from unmodified M2 commit source in a separate worktree.",
            "M3 candidate binary built with identical compiler flags; same datasets/seeds/generator.",
        ],
    }
    (out / "environment.json").write_text(json.dumps(environment, indent=2) + "\n")

    metas: list[dict] = []
    for task in schedule:
        meta = run_launch(task, task["schedule_index"], args, cpu, out)
        metas.append(meta)
        print(
            f"[{task['schedule_index']:03d}/{len(schedule):03d}] "
            f"{task['phase']:9s} {task['binary']:9s} "
            f"{task['workload']['name']} {task['workload']['count']} "
            f"p{task['workload']['payload_bytes']} "
            f"wall={meta['elapsed_wall_seconds']}s "
            f"valid={meta['technical_valid']}",
            flush=True,
        )
        if not meta["technical_valid"]:
            print(f"  technical failure: {meta.get('failure_reason')}", flush=True)
    (out / "launch_metadata.json").write_text(json.dumps(metas, indent=2) + "\n")
    environment_after = dict(environment)
    environment_after.update({
        "finished_utc": utc_now(),
        "governor_after": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_governor"),
        "frequency_khz_after": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_cur_freq"),
        "loadavg_after": read_text("/proc/loadavg"),
    })
    (out / "environment_after.json").write_text(json.dumps(environment_after, indent=2) + "\n")
    failed = [m for m in metas if not m["technical_valid"]]
    print(f"completed {len(metas)} launches; technical failures={len(failed)}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
