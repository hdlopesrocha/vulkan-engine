#!/usr/bin/env python3
"""Controlled three-version M2/M3/M4 CPU benchmark orchestrator for M4.

Runs exact committed M2, M3 and M4 binaries under one preregistered
pinned-CPU interleaved schedule, plus a clearly separated M3/M4 supplementary
Radix 8/11/16/adaptive matrix. CPU-only algorithmic measurements; no GPU claims.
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

SCHEMA = "m4-cpu-refinement-v1"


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


def cpu_busy_snapshot() -> dict[int, tuple[int, int]]:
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
    before = cpu_busy_snapshot()
    time.sleep(sample_seconds)
    after = cpu_busy_snapshot()
    util: dict[int, float] = {}
    for cpu in sorted(before.keys() & after.keys()):
        di = after[cpu][0] - before[cpu][0]
        dt = after[cpu][1] - before[cpu][1]
        util[cpu] = 0.0 if dt <= 0 else 100.0 * (1.0 - di / dt)
    if not util:
        return 0, {"selection": "fallback_cpu0", "per_cpu_busy_percent": {}}
    chosen = min(util, key=lambda c: (util[c], c))
    return chosen, {
        "per_cpu_busy_percent": {str(k): round(v, 2) for k, v in sorted(util.items())},
        "selection": "lowest_observed_busy_over_2s_sample",
        "sample_seconds": sample_seconds,
        "selected_cpu": chosen,
    }


def host_snapshot(cpu: int) -> dict:
    base = Path(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq")
    return {
        "timestamp_utc": utc_now(),
        "loadavg": read_text("/proc/loadavg"),
        "governor": read_text(str(base / "scaling_governor")),
        "frequency_khz": read_text(str(base / "scaling_cur_freq")),
        "target_cpu": cpu,
        "cpu_busy_snapshot": cpu_busy_snapshot(),
    }


def cpu_busy_delta(before: dict[int, tuple[int, int]],
                   after: dict[int, tuple[int, int]], cpu: int):
    if cpu not in before or cpu not in after:
        return None
    di = after[cpu][0] - before[cpu][0]
    dt = after[cpu][1] - before[cpu][1]
    if dt <= 0:
        return None
    return round(100.0 * (1.0 - di / dt), 2)


def build_principal_workloads() -> list[dict]:
    w = []
    for payload in (0, 96):
        for name in ("mixed", "secondary_coherent", "secondary_divergent",
                     "multi_root_prefix"):
            for count in (1_000_000, 4_000_000):
                w.append({"name": name, "count": count,
                          "rays_override": count, "payload_bytes": payload})
        w.append({"name": "primary_coherent_1280x720", "count": 921_600,
                  "rays_override": None, "payload_bytes": payload})
    return w


def build_schedule(args) -> list[dict]:
    tasks = []
    workloads = build_principal_workloads()
    rng = random.Random(args.schedule_seed)
    order = list(range(len(workloads)))
    rng.shuffle(order)
    versions = ["m2", "m3", "m4"]
    idx = 0
    for pair_pos, wi in enumerate(order):
        w = workloads[wi]
        start = pair_pos % len(versions)
        order_v = [versions[(start + j) % len(versions)] for j in range(3)]
        for label in order_v:
            tasks.append({
                "schedule_index": idx, "phase": "principal",
                "launch_index": None, "binary": label,
                "protocol_tag": "m4-principal", "workload": w,
                "warmup": args.principal_warmup, "repeats": args.principal_repeats,
            })
            idx += 1
    for launch in range(args.scaling_launches):
        for ci, count in enumerate((1_000_000, 4_000_000)):
            w = {"name": "mixed", "count": count, "rays_override": count,
                 "payload_bytes": 0}
            start = (launch + ci) % 3
            order_v = [versions[(start + j) % 3] for j in range(3)]
            for label in order_v:
                tasks.append({
                    "schedule_index": idx, "phase": "scaling",
                    "launch_index": launch, "binary": label,
                    "protocol_tag": f"m4-scaling-launch{launch}",
                    "workload": w,
                    "warmup": args.scaling_warmup,
                    "repeats": args.scaling_repeats,
                })
                idx += 1
    # Supplementary Radix 8/11/16 + adaptive matrix: M3/M4 only, --extras.
    for pair_pos, (ds, count) in enumerate([
            ("mixed", 1_000_000), ("mixed", 4_000_000),
            ("secondary_coherent", 1_000_000), ("secondary_coherent", 4_000_000)]):
        w = {"name": ds, "count": count, "rays_override": count,
             "payload_bytes": 0}
        order_v = ["m3", "m4"] if pair_pos % 2 == 0 else ["m4", "m3"]
        for label in order_v:
            tasks.append({
                "schedule_index": idx, "phase": "radix_supplementary",
                "launch_index": None, "binary": label,
                "protocol_tag": "m4-radix-supplementary",
                "workload": w, "extras": True,
                "warmup": args.supplementary_warmup,
                "repeats": args.supplementary_repeats,
            })
            idx += 1
    return tasks


def prereg_text(args, cpu: int, selection: dict, hashes: dict) -> str:
    w = build_principal_workloads()
    lines = [
        "M4 PREREGISTRATION (written before the first controlled launch)",
        f"created_utc={utc_now()}",
        f"benchmark_schema={SCHEMA}",
        "generator_version=raygen-v1 (unchanged from M2/M3)",
        f"m2_revision={args.m2_rev}",
        f"m3_revision={args.m3_rev}",
        f"m4_revision={args.m4_rev}",
        f"m2_binary={args.m2_bin} sha256={hashes['m2']}",
        f"m3_binary={args.m3_bin} sha256={hashes['m3']}",
        f"m4_binary={args.m4_bin} sha256={hashes['m4']}",
        f"build_flags={args.build_flags}",
        f"seed={args.seed} schedule_seed={args.schedule_seed}",
        f"max_memory_mb={args.max_memory_mb}",
        "",
        "AFFINITY/HOST POLICY",
        "One logical CPU chosen by 2 s /proc/stat lowest user+system busy sample (tie lowest CPU),",
        "not assuming CPU0. Every M2/M3/M4 launch pinned with taskset -c <cpu>; effective affinity/CPU,",
        "topology/sibling, governor, frequency and loadavg recorded before/after each launch.",
        "Governor/frequency never modified; no privilege escalation.",
        f"selected_cpu={cpu}",
        f"cpu_selection={json.dumps(selection, sort_keys=True)}",
        "",
        "THREE-VERSION PRINCIPAL MATRIX (same workloads/seeds/boundaries all versions)",
        f"warmup={args.principal_warmup} unmeasured; repeats={args.principal_repeats} measured per launch",
        "Deterministic shuffled workload order; M2/M3/M4 execution order rotated per workload pair.",
    ]
    for x in w:
        lines.append(f"  - {x['name']}:{x['count']}:p{x['payload_bytes']}")
    lines += [
        "",
        "SCALING REPLICATION",
        f"mixed payload0 counts=1000000,4000000; {args.scaling_launches} independent process launches "
        f"per version; warmup={args.scaling_warmup} repeats={args.scaling_repeats}; rotated M2/M3/M4 order.",
        "",
        "SUPPLEMENTARY RADIX MATRIX (separate, not part of matched Gate C)",
        "--extras for M3/M4 only on mixed/secondary_coherent 1M/4M payload0; "
        f"warmup={args.supplementary_warmup} repeats={args.supplementary_repeats}; "
        "compares radix8/11/16 and M4 adaptive; M2 lacks Radix16/adaptive and is not mixed in.",
        "",
        "EXCLUSION CRITERIA",
        "Exclude a launch only for technical invalidity: nonzero exit, missing benchmark.json, zero cases,",
        "validation/determinism failure, or effective CPU/affinity mismatch. No slow/noisy run excluded.",
        "",
        "GATE C STRICT PREREGISTERED FORMULA (threshold unchanged 5.0)",
        "- For every matched non-S0 workload/strategy with both 1M+4M principal medians,",
        "  M4 R_total = median_total(4M)/median_total(1M) <= 5.0. EVERY applicable row must pass.",
        "- Every applicable M4 4M strategy median total <= 1200 ms.",
        "- At least one M4 1M non-S0 config median total <= 250 ms AND non-sort",
        "  (keygen+classify+compact+reconstruct) <= 100 ms.",
        "- Correctness/determinism, grouping no >1% designated-proxy regression, Gate D memory pass,",
        "  valid/repeatable controlled runs, and all applicable workload/stage ratios reported.",
        "- One failing row = Gate C FAIL; do not exclude payload96 S4, average away, change denominator,",
        "  generator, seed, or measurement boundaries. M2/M3 results are reported but threshold applies to M4.",
        "",
        "GATE D MEMORY",
        "Max 512 bytes/ray for applicable >=1M non-S0 workloads; 1536 MiB guarded budget;",
        "actual vector allocation/used, RSS/HWM, conservative pre-allocation estimate/skip-before-alloc.",
        "",
        "NOISE CRITERIA",
        "If host loadavg > 8 or >20% of M4 principal non-S0 cases have within-launch IQR > 25% of median,",
        "threshold-passing Gate C can only be PASS WITH LIMITATIONS.",
        "",
        "CORRECTNESS/GROUPING",
        "Full M2+M3 correctness suite plus M4 PO2/S4-derivation/fast-path equivalence tests;",
        "normal + ASan/UBSan; benchmark validation/determinism; canonical Morton unchanged/passing.",
        "Grouping metrics/order/mapping/result hashes compared M2/M3/M4; exact semantics expected;",
        ">1% regression on designated proxies blocks pass until explained.",
        "END OF PREREGISTRATION (immutable after first launch)",
        "",
    ]
    return "\n".join(lines)


def run_launch(task: dict, args, cpu: int, out: Path) -> dict:
    w = task["workload"]
    label = task["binary"]
    binary = Path({"m2": args.m2_bin, "m3": args.m3_bin,
                   "m4": args.m4_bin}[label])
    rev = {"m2": args.m2_rev, "m3": args.m3_rev,
           "m4": args.m4_rev}[label]
    phase_dir = task["phase"]
    linfo = (f"launch{task['launch_index']:02d}_"
             if task["launch_index"] is not None else "")
    rdir = out / "runs" / phase_dir / linfo / (
        f"{task['schedule_index']:03d}_{label}_{w['name']}_{w['count']}_"
        f"p{w['payload_bytes']}")
    rdir.mkdir(parents=True, exist_ok=True)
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
        "--output", str(rdir),
        "--baseline-commit", args.m2_rev,
        "--build-flags", args.build_flags,
    ]
    if w.get("rays_override") is not None:
        cmd += ["--rays", str(w["rays_override"])]
    if label in ("m3", "m4"):
        cmd += ["--source-revision", rev, "--protocol-tag", task["protocol_tag"]]
    if task.get("extras"):
        cmd.append("--extras")
    meta = {
        "schedule_index": task["schedule_index"],
        "phase": task["phase"],
        "launch_index": task["launch_index"],
        "binary": label, "binary_path": str(binary),
        "binary_sha256": sha256_file(binary),
        "source_revision_expected": rev,
        "protocol_tag": task["protocol_tag"],
        "workload": w, "extras": bool(task.get("extras", False)),
        "warmup": task["warmup"], "repeats": task["repeats"],
        "command": cmd, "run_dir": str(rdir),
        "started_utc": utc_now(),
    }
    busy_before = cpu_busy_snapshot()
    meta["host_before"] = host_snapshot(cpu)
    t0 = time.monotonic()
    log_path = rdir / "run.log"
    with open(log_path, "w") as logf:
        proc = subprocess.run(cmd, stdout=logf, stderr=subprocess.STDOUT,
                              check=False)
    wall = time.monotonic() - t0
    busy_after = cpu_busy_snapshot()
    meta["host_after"] = host_snapshot(cpu)
    meta["elapsed_wall_seconds"] = round(wall, 3)
    meta["exit_code"] = proc.returncode
    meta["log_path"] = str(log_path)
    meta["target_cpu_busy_percent_during_launch"] = cpu_busy_delta(
        busy_before, busy_after, cpu)
    bj = rdir / "benchmark.json"
    meta["benchmark_json"] = str(bj)
    valid = proc.returncode == 0 and bj.exists()
    if valid:
        try:
            data = json.loads(bj.read_text())
            cases = data.get("cases", [])
            meta["case_count"] = len(cases)
            meta["source_revision_reported"] = data.get("source_revision")
            env = data.get("environment", {})
            if isinstance(env.get("start"), dict):
                meta["effective_cpu_start"] = env["start"].get("effective_cpu")
                meta["effective_cpu_end"] = env.get("end", {}).get("effective_cpu")
                meta["governor_start"] = env["start"].get("governor")
                meta["governor_end"] = env.get("end", {}).get("governor")
                meta["frequency_khz_start"] = env["start"].get("frequency_khz")
                meta["frequency_khz_end"] = env.get("end", {}).get("frequency_khz")
            else:
                aff = str(env.get("affinity", ""))
                try:
                    aset = {int(x) for x in aff.split(",") if x.strip()}
                except ValueError:
                    aset = set()
                eff = next(iter(aset)) if len(aset) == 1 else None
                meta["effective_cpu_start"] = eff
                meta["effective_cpu_end"] = eff
                meta["governor_start"] = env.get("governor")
                meta["governor_end"] = env.get("governor")
                meta["frequency_khz_start"] = "not_recorded_by_m2_schema"
                meta["frequency_khz_end"] = "not_recorded_by_m2_schema"
                meta["affinity_reported"] = aff
            if not cases or any(not c.get("validation", {}).get("passed", False)
                                for c in cases):
                valid = False
                meta["failure_reason"] = "zero_cases_or_validation_failure"
            elif any(not c.get("deterministic_repeats", False) for c in cases):
                valid = False
                meta["failure_reason"] = "determinism_failure"
            elif (meta.get("effective_cpu_start") != cpu or
                  meta.get("effective_cpu_end") != cpu):
                valid = False
                meta["failure_reason"] = "affinity_mismatch"
            elif label in ("m3", "m4") and meta.get("source_revision_reported") != rev:
                valid = False
                meta["failure_reason"] = "source_revision_mismatch"
        except Exception as exc:  # noqa: BLE001
            valid = False
            meta["failure_reason"] = f"json_error: {exc}"
    else:
        meta["failure_reason"] = "nonzero_exit_or_missing_json"
    meta["technical_valid"] = bool(valid)
    meta["finished_utc"] = utc_now()
    (rdir / "launch_meta.json").write_text(json.dumps(meta, indent=2) + "\n")
    return meta


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--m2-bin", required=True)
    ap.add_argument("--m3-bin", required=True)
    ap.add_argument("--m4-bin", required=True)
    ap.add_argument("--m2-rev", default="9ea590373eac28e66941c6eb00a4ccb36e302de9")
    ap.add_argument("--m3-rev", default="fa85e6c92fb09bc7de01670b062ebc35e9bedb54")
    ap.add_argument("--m4-rev", required=True)
    ap.add_argument("--build-flags",
                    default="-std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter")
    ap.add_argument("--cpu", default="auto")
    ap.add_argument("--seed", type=int, default=20261231)
    ap.add_argument("--schedule-seed", type=int, default=20270104)
    ap.add_argument("--max-memory-mb", type=int, default=1536)
    ap.add_argument("--principal-warmup", type=int, default=2)
    ap.add_argument("--principal-repeats", type=int, default=9)
    ap.add_argument("--scaling-launches", type=int, default=5)
    ap.add_argument("--scaling-warmup", type=int, default=2)
    ap.add_argument("--scaling-repeats", type=int, default=1)
    ap.add_argument("--supplementary-warmup", type=int, default=2)
    ap.add_argument("--supplementary-repeats", type=int, default=9)
    ap.add_argument("--write-prereg-only", action="store_true")
    ap.add_argument("--require-existing-prereg", action="store_true")
    args = ap.parse_args()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    hashes = {
        "m2": sha256_file(Path(args.m2_bin)),
        "m3": sha256_file(Path(args.m3_bin)),
        "m4": sha256_file(Path(args.m4_bin)),
    }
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
    prereg = out / "m4-preregistration.txt"
    if args.require_existing_prereg:
        if not prereg.exists():
            print("missing existing preregistration", file=sys.stderr)
            return 2
    else:
        if prereg.exists():
            print("refusing to overwrite existing preregistration", file=sys.stderr)
            return 2
        prereg.write_text(prereg_text(args, cpu, selection, hashes))
    if args.write_prereg_only:
        print(f"preregistration written: {prereg}")
        return 0

    schedule = build_schedule(args)
    (out / "schedule.json").write_text(json.dumps({
        "schema_version": SCHEMA, "created_utc": utc_now(),
        "selected_cpu": cpu, "schedule_seed": args.schedule_seed,
        "tasks": schedule,
    }, indent=2) + "\n")
    env = {
        "schema_version": SCHEMA, "created_utc": utc_now(),
        "m2_rev": args.m2_rev, "m3_rev": args.m3_rev, "m4_rev": args.m4_rev,
        "m2_bin": args.m2_bin, "m2_sha256": hashes["m2"],
        "m3_bin": args.m3_bin, "m3_sha256": hashes["m3"],
        "m4_bin": args.m4_bin, "m4_sha256": hashes["m4"],
        "build_flags": args.build_flags,
        "compiler": subprocess.check_output(["g++", "--version"], text=True).splitlines()[0],
        "kernel": read_text("/proc/version"),
        "os": read_text("/etc/os-release").splitlines()[0] if Path("/etc/os-release").exists() else "unknown",
        "lscpu": subprocess.check_output(["lscpu"], text=True, stderr=subprocess.DEVNULL),
        "cpu_selection": selection,
        "governor_before": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_governor"),
        "frequency_khz_before": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_cur_freq"),
        "loadavg_before": read_text("/proc/loadavg"),
    }
    (out / "environment.json").write_text(json.dumps(env, indent=2) + "\n")
    metas = []
    for task in schedule:
        meta = run_launch(task, args, cpu, out)
        metas.append(meta)
        print(f"[{task['schedule_index']:03d}/{len(schedule):03d}] "
              f"{task['phase']:18s} {task['binary']:2s} "
              f"{task['workload']['name']} {task['workload']['count']} "
              f"p{task['workload']['payload_bytes']} "
              f"wall={meta['elapsed_wall_seconds']}s valid={meta['technical_valid']}",
              flush=True)
        if not meta["technical_valid"]:
            print(f"  technical failure: {meta.get('failure_reason')}", flush=True)
    (out / "launch_metadata.json").write_text(json.dumps(metas, indent=2) + "\n")
    env_after = dict(env)
    env_after.update({
        "finished_utc": utc_now(),
        "governor_after": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_governor"),
        "frequency_khz_after": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_cur_freq"),
        "loadavg_after": read_text("/proc/loadavg"),
    })
    (out / "environment_after.json").write_text(json.dumps(env_after, indent=2) + "\n")
    failed = [m for m in metas if not m["technical_valid"]]
    print(f"completed {len(metas)} launches; technical failures={len(failed)}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
