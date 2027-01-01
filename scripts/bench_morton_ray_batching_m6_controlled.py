#!/usr/bin/env python3
"""Controlled five-version M2/M3/M4/M5/M6 CPU benchmark orchestrator for M6.

Runs exact committed M2-M6 binaries under one preregistered pinned-CPU
interleaved schedule on a verified quiet physical core (SMT sibling sampled
and monitored), plus separated M5/M6 and broad M6 Radix 8/11/16/adaptive
matrices and M6 fused-vs-separate compact-key classification comparison.
CPU-only algorithmic measurements; no GPU claims.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import random
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

SCHEMA = "m6-cpu-payload-gather-refinement-v1"
VERSIONS = ["m2", "m3", "m4", "m5", "m6"]
QUIET_SAMPLE_SECONDS = 3.0
QUIET_MAX_SIBLING_BUSY_PERCENT = 5.0
QUIET_MAX_SIBLING_SUM_PERCENT = 10.0
DISPERSION_STDDEV_FRACTION = 0.10
DISPERSION_RANGE_FRACTION = 0.30
HOST_MAX_LOADAVG1 = 4.0
HOST_MAX_SIBLING_BUSY_PERCENT = 5.0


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


def parse_cpu_list(text: str) -> list[int]:
    out: list[int] = []
    for part in text.strip().split(","):
        if not part:
            continue
        if "-" in part:
            a, b = part.split("-", 1)
            out.extend(range(int(a), int(b) + 1))
        else:
            out.append(int(part))
    return sorted(set(out))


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


def cpu_topology() -> dict[int, dict]:
    topo: dict[int, dict] = {}
    base = Path("/sys/devices/system/cpu")
    for p in sorted(base.glob("cpu[0-9]*")):
        try:
            cpu = int(p.name[3:])
        except ValueError:
            continue
        raw = read_text(str(p / "topology/thread_siblings_list"), "")
        siblings = parse_cpu_list(raw) if raw else [cpu]
        if cpu not in siblings:
            siblings = sorted(set(siblings + [cpu]))
        topo[cpu] = {
            "siblings": siblings,
            "thread_siblings_raw": raw,
            "sibling_cpu": next((s for s in siblings if s != cpu), None),
            "core_id": read_text(str(p / "topology/core_id"), ""),
            "physical_package_id": read_text(str(p / "topology/physical_package_id"), ""),
        }
    return topo


def choose_cpu(sample_seconds: float = QUIET_SAMPLE_SECONDS,
               explicit: int | None = None):
    topo = cpu_topology()
    before = cpu_busy_snapshot()
    time.sleep(sample_seconds)
    after = cpu_busy_snapshot()
    util: dict[int, float] = {}
    for cpu in sorted(before.keys() & after.keys()):
        di = after[cpu][0] - before[cpu][0]
        dt = after[cpu][1] - before[cpu][1]
        util[cpu] = 0.0 if dt <= 0 else 100.0 * (1.0 - di / dt)
    groups: dict[tuple[int, ...], list[int]] = {}
    for cpu in sorted(topo):
        sibs = tuple(topo[cpu]["siblings"])
        groups.setdefault(sibs, []).append(cpu)
    cores = []
    for sibs, members in groups.items():
        vals = [util.get(c, 0.0) for c in members]
        max_b = round(max(vals), 2) if vals else 0.0
        sum_b = round(sum(vals), 2)
        cores.append({
            "siblings": list(sibs),
            "members": members,
            "max_sibling_busy_percent": max_b,
            "sum_sibling_busy_percent": sum_b,
            "qualified_quiet": (max_b <= QUIET_MAX_SIBLING_BUSY_PERCENT and
                                sum_b <= QUIET_MAX_SIBLING_SUM_PERCENT),
        })
    cores.sort(key=lambda c: (c["max_sibling_busy_percent"],
                              c["sum_sibling_busy_percent"],
                              min(c["members"])))
    if explicit is not None:
        if explicit not in topo:
            raise SystemExit(f"explicit CPU {explicit} not in topology")
        chosen = explicit
        selected_core = next(c for c in cores if chosen in c["members"])
        selection_kind = "explicit_cpu_with_smt_sibling_verification"
    else:
        selected_core = cores[0]
        chosen = min(selected_core["members"],
                     key=lambda c: (util.get(c, 100.0), c))
        selection_kind = "quietest_physical_smt_core_over_3s_proc_stat_sample"
    sibling = topo[chosen]["sibling_cpu"]
    sib_verified = bool(
        sibling is not None and
        topo[chosen]["core_id"] != "" and
        topo[chosen]["core_id"] == topo.get(sibling, {}).get("core_id") and
        sibling in topo[chosen]["siblings"])
    # Recompute sibling/target sampled utilization for the chosen logical CPU.
    chosen_sampled = util.get(chosen)
    sibling_sampled = util.get(sibling) if sibling is not None else None
    selection = {
        "selection": selection_kind,
        "sample_seconds": sample_seconds,
        "quiet_policy": {
            "max_sibling_busy_percent": QUIET_MAX_SIBLING_BUSY_PERCENT,
            "max_sibling_sum_percent": QUIET_MAX_SIBLING_SUM_PERCENT,
            "requirement": "selected physical core max and sum sibling busy must meet quiet thresholds; if none qualify, least-active core is used and documented honestly",
        },
        "per_cpu_busy_percent": {str(k): round(v, 2) for k, v in sorted(util.items())},
        "topology": {str(k): v for k, v in sorted(topo.items())},
        "physical_cores": cores,
        "selected_core": selected_core,
        "selected_cpu": chosen,
        "selected_sampled_busy_percent": chosen_sampled,
        "selected_cpu_siblings": topo[chosen]["siblings"],
        "selected_sibling_cpu": sibling,
        "selected_sibling_sampled_busy_percent": sibling_sampled,
        "smt_siblings_verified": sib_verified,
        "quiet_core_qualified": bool(selected_core.get("qualified_quiet", False)),
        "true_isolated_core_available": False,
        "isolation_note": "No offline/IRQ-isolated logical CPU exists on this shared host; the quietest verified physical SMT pair is selected from a 3 s /proc/stat sample, with the quiet qualification and per-launch target/sibling utilization recorded. No privilege/governor/frequency/affinity changes are made.",
    }
    return chosen, sibling, selection


def host_snapshot(cpu: int, sibling: int | None) -> dict:
    base = Path(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq")
    sib_base = (Path(f"/sys/devices/system/cpu/cpu{sibling}/cpufreq")
                if sibling is not None else None)
    return {
        "timestamp_utc": utc_now(),
        "loadavg": read_text("/proc/loadavg"),
        "governor": read_text(str(base / "scaling_governor")),
        "frequency_khz": read_text(str(base / "scaling_cur_freq")),
        "sibling_cpu": sibling,
        "sibling_frequency_khz": (
            read_text(str(sib_base / "scaling_cur_freq"))
            if sib_base is not None else "none"),
        "target_cpu": cpu,
        "cpu_busy_snapshot": cpu_busy_snapshot(),
    }


def cpu_busy_delta(before: dict[int, tuple[int, int]],
                   after: dict[int, tuple[int, int]], cpu: int | None):
    if cpu is None or cpu not in before or cpu not in after:
        return None
    di = after[cpu][0] - before[cpu][0]
    dt = after[cpu][1] - before[cpu][1]
    if dt <= 0:
        return None
    return round(100.0 * (1.0 - di / dt), 2)


def loadavg1(snapshot: dict) -> float | None:
    try:
        return float(str(snapshot.get("loadavg", "")).split()[0])
    except (ValueError, IndexError):
        return None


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
    idx = 0
    for pair_pos, wi in enumerate(order):
        w = workloads[wi]
        start = pair_pos % len(VERSIONS)
        order_v = [VERSIONS[(start + j) % len(VERSIONS)]
                   for j in range(len(VERSIONS))]
        for label in order_v:
            tasks.append({
                "schedule_index": idx, "phase": "principal",
                "launch_index": None, "binary": label,
                "protocol_tag": "m6-principal", "workload": w,
                "classification_mode": "auto" if label in ("m5", "m6") else None,
                "warmup": args.principal_warmup,
                "repeats": args.principal_repeats,
            })
            idx += 1
    for launch in range(args.scaling_launches):
        for ci, count in enumerate((1_000_000, 4_000_000)):
            w = {"name": "mixed", "count": count, "rays_override": count,
                 "payload_bytes": 0}
            start = (launch + ci) % len(VERSIONS)
            order_v = [VERSIONS[(start + j) % len(VERSIONS)]
                       for j in range(len(VERSIONS))]
            for label in order_v:
                tasks.append({
                    "schedule_index": idx, "phase": "scaling",
                    "launch_index": launch, "binary": label,
                    "protocol_tag": f"m6-scaling-launch{launch}",
                    "workload": w,
                    "classification_mode": "auto" if label in ("m5", "m6") else None,
                    "warmup": args.scaling_warmup,
                    "repeats": args.scaling_repeats,
                })
                idx += 1
    # Selected radix supplementary: M5/M6 mixed+secondary p0 1M/4M.
    selected_radix = [
        ("mixed", 1_000_000, 0), ("mixed", 4_000_000, 0),
        ("secondary_coherent", 1_000_000, 0),
        ("secondary_coherent", 4_000_000, 0)]
    for pair_pos, (ds, count, payload) in enumerate(selected_radix):
        w = {"name": ds, "count": count, "rays_override": count,
             "payload_bytes": payload}
        vers = ["m5", "m6"] if pair_pos % 2 == 0 else ["m6", "m5"]
        for label in vers:
            tasks.append({
                "schedule_index": idx, "phase": "radix_selected",
                "launch_index": None, "binary": label,
                "protocol_tag": "m6-radix-selected",
                "workload": w, "extras": True,
                "classification_mode": "auto",
                "warmup": args.radix_warmup,
                "repeats": args.radix_repeats,
            })
            idx += 1
    # Broad M6 radix matrix: mixed/multi-root/secondary at p0/p96 1M/4M and
    # primary at p0/p96 (921600). M6-only, separate from Gate C.
    broad = []
    for payload in (0, 96):
        for ds in ("mixed", "multi_root_prefix", "secondary_coherent"):
            for count in (1_000_000, 4_000_000):
                broad.append({"name": ds, "count": count,
                              "rays_override": count,
                              "payload_bytes": payload})
        broad.append({"name": "primary_coherent_1280x720",
                      "count": 921_600, "rays_override": None,
                      "payload_bytes": payload})
    for w in broad:
        tasks.append({
            "schedule_index": idx, "phase": "radix_broad_m6",
            "launch_index": None, "binary": "m6",
            "protocol_tag": "m6-radix-broad",
            "workload": w, "extras": True,
            "classification_mode": "auto",
            "warmup": args.radix_warmup,
            "repeats": args.radix_repeats,
        })
        idx += 1
    # M6-only fused-vs-separate compact-key classification comparison on the
    # M6 target/regressed workload set.
    class_workloads = [
        ("mixed", 1_000_000, 0), ("mixed", 4_000_000, 0),
        ("mixed", 1_000_000, 96), ("mixed", 4_000_000, 96),
        ("multi_root_prefix", 1_000_000, 96),
        ("multi_root_prefix", 4_000_000, 96)]
    for pair_pos, (ds, count, payload) in enumerate(class_workloads):
        w = {"name": ds, "count": count, "rays_override": count,
             "payload_bytes": payload}
        modes = ["fused", "separate"] if pair_pos % 2 == 0 else ["separate", "fused"]
        for mode in modes:
            tasks.append({
                "schedule_index": idx, "phase": "classification_supplementary",
                "launch_index": None, "binary": "m6",
                "protocol_tag": f"m6-classification-{mode}",
                "workload": w, "extras": False,
                "classification_mode": mode,
                "warmup": args.classification_warmup,
                "repeats": args.classification_repeats,
            })
            idx += 1
    return tasks


def prereg_text(args, cpu: int, sibling: int | None, selection: dict,
                hashes: dict) -> str:
    w = build_principal_workloads()
    lines = [
        "M6 PREREGISTRATION (written before the first controlled launch)",
        f"created_utc={utc_now()}",
        f"benchmark_schema={SCHEMA}",
        "generator_version=raygen-v1 (unchanged from M2/M3/M4/M5)",
        f"m2_revision={args.m2_rev}",
        f"m3_revision={args.m3_rev}",
        f"m4_revision={args.m4_rev}",
        f"m5_revision={args.m5_rev}",
        f"m6_revision={args.m6_rev}",
        f"m2_binary={args.m2_bin} sha256={hashes['m2']}",
        f"m3_binary={args.m3_bin} sha256={hashes['m3']}",
        f"m4_binary={args.m4_bin} sha256={hashes['m4']}",
        f"m5_binary={args.m5_bin} sha256={hashes['m5']}",
        f"m6_binary={args.m6_bin} sha256={hashes['m6']}",
        f"build_flags={args.build_flags}",
        f"seed={args.seed} schedule_seed={args.schedule_seed}",
        f"max_memory_mb={args.max_memory_mb}",
        "",
        "QUIET-HOST AFFINITY / SMT POLICY (preregistered)",
        f"Physical SMT topology read from sysfs; {QUIET_SAMPLE_SECONDS:.0f} s /proc/stat sample selects the physical",
        "core with lowest max(sibling busy), then least-busy logical CPU in that pair (tie lowest CPU).",
        f"Quiet qualification requires selected physical core max sibling busy <= {QUIET_MAX_SIBLING_BUSY_PERCENT:.1f}% AND",
        f"sum sibling busy <= {QUIET_MAX_SIBLING_SUM_PERCENT:.1f}%; if no core qualifies, the least-active core is used and",
        "documented honestly as not quiet-qualified. No offline/IRQ-isolated CPU exists on this shared host.",
        "Every M2/M3/M4/M5/M6 launch pinned with taskset -c <cpu>; binary effective CPU/affinity, sibling topology,",
        "governor, target/sibling frequency, loadavg and all-core /proc/stat snapshots recorded before/after",
        "every launch; target/sibling utilization during each launch derived from these snapshots.",
        "Governor/frequency/affinity are never changed and no privilege escalation is used.",
        f"selected_cpu={cpu} selected_smt_sibling={sibling} smt_siblings_verified={selection.get('smt_siblings_verified')}",
        f"quiet_core_qualified={selection.get('quiet_core_qualified')}",
        f"true_isolated_core_available={selection.get('true_isolated_core_available')}",
        f"cpu_selection={json.dumps(selection, sort_keys=True)}",
        "",
        "FIVE-VERSION PRINCIPAL MATRIX (M2/M3/M4/M5/M6, identical workloads/seeds/boundaries)",
        f"warmup={args.principal_warmup} unmeasured; repeats={args.principal_repeats} measured per launch",
        "Deterministic shuffled workload order; five-version execution order rotated per workload.",
        "M5/M6 Auto classification: separate compact-key classification for global non-bucket paths;",
        "fused direct-field classification for bucket/group paths (S1 tiles, S4 tile-local, S5).",
    ]
    for x in w:
        lines.append(f"  - {x['name']}:{x['count']}:p{x['payload_bytes']}")
    lines += [
        "",
        "SCALING REPLICATION",
        f"mixed payload0 counts=1000000,4000000; {args.scaling_launches} independent launches per version;",
        f"warmup={args.scaling_warmup} repeats={args.scaling_repeats}; rotated M2/M3/M4/M5/M6 order.",
        "",
        "SUPPLEMENTARY RADIX MATRIX (separate, not matched Gate C)",
        f"M5/M6 selected --extras: mixed/secondary_coherent p0 1M/4M ({8} launches),",
        f"warmup={args.radix_warmup} repeats={args.radix_repeats}; plus M6-only broad --extras on",
        "mixed/multi_root_prefix/secondary_coherent p0/p96 1M/4M and primary 1280x720 p0/p96",
        f"(14 launches), warmup={args.radix_warmup} repeats={args.radix_repeats};",
        "compares radix 8/11/16/adaptive and records digit bits, executed/configured/skipped passes,",
        "histogram/scratch bytes, sort/total median and 4M/1M ratio; exact hashes required.",
        "",
        "SUPPLEMENTARY M6 FUSED-VS-SEPARATE CLASSIFICATION MATRIX (separate, not Gate C)",
        "M6-only on mixed p0/p96 1M/4M and multi_root_prefix p96 1M/4M, identical strategies,",
        f"warmup={args.classification_warmup} repeats={args.classification_repeats}; exact order/mapping/result hashes required.",
        "",
        "EXCLUSION CRITERIA (preregistered, symmetric across versions)",
        "- A launch is technically invalid only for nonzero exit, missing/invalid benchmark.json,",
        "  zero cases, validation/determinism failure, effective CPU/affinity mismatch, or",
        "  M3/M4/M5/M6 reported source-revision mismatch.",
        "- Slow or host-noisy VALID launches are NEVER excluded from medians, ratios or Gate C;",
        "  all raw data is retained. No performance-run rerun-for-pass exists.",
        "- If a technical invalidity occurs, raw data is retained; the matrix is reported incomplete",
        "  unless a separately documented symmetric rerun of affected workload/version slots is",
        "  performed and retained with raw failure data.",
        "",
        "GATE C STRICT PREREGISTERED FORMULA (threshold unchanged 5.0)",
        "- For every matched non-S0 workload/strategy with both 1M+4M principal medians,",
        "  M6 R_total = median_total(4M)/median_total(1M) <= 5.0. EVERY applicable row must pass.",
        "- Every applicable M6 4M strategy median total <= 1200 ms.",
        "- At least one M6 1M non-S0 config median total <= 250 ms AND non-sort",
        "  (keygen+classify+compact+reconstruct) <= 100 ms.",
        "- Correctness/determinism, grouping no >1% designated-proxy regression, Gate D memory pass,",
        "  valid/repeatable controlled runs, and all applicable workload/stage ratios reported.",
        "- One failing row = Gate C FAIL; do not exclude payload96 S4, average away, change denominator,",
        "  generator, seed, or measurement boundaries. M2-M5 results are reported context.",
        "",
        "GATE D MEMORY",
        "Max 512 bytes/ray for applicable >=1M non-S0 workloads; 1536 MiB guarded budget;",
        "actual vector allocation/used, RSS/HWM, conservative pre-allocation estimate/skip-before-alloc.",
        "",
        "DISPERSION / HOST-NOISE / SPIKE CRITERIA (preregistered)",
        f"- Per-launch dispersion check on every M6 principal non-S0 case: flag if stddev_ms/median_ms > {DISPERSION_STDDEV_FRACTION:.2f}",
        f"  OR (max_ms-min_ms)/median_ms > {DISPERSION_RANGE_FRACTION:.2f}.",
        f"- Host-load/spike check on every M6 principal launch: flag if loadavg1 before/after > {HOST_MAX_LOADAVG1:.1f}",
        f"  OR SMT-sibling busy percent during launch > {HOST_MAX_SIBLING_BUSY_PERCENT:.1f}%.",
        "- If ANY M6 principal launch/case triggers a dispersion or host/spike flag, strict Gate C",
        "  cannot be declared PASS under repeatable quiet-host measurement even if every ratio <=5.0;",
        "  the threshold-passing outcome is PASS WITH LIMITATIONS with all raw/flagged launches retained.",
        "- Flags never remove data or change medians; they only constrain the verdict. If the host is",
        "  too noisy/flagged, report PASS WITH LIMITATIONS or BLOCKED honestly.",
        "",
        "CORRECTNESS/GROUPING",
        "Full M2-M5 correctness suite plus M6 gather/payload byte equivalence, exact guard-tier keygen",
        "equivalence and adaptive radix tests; normal + ASan/UBSan; benchmark validation/determinism;",
        "canonical Morton unchanged/passing. Grouping metrics/order/mapping/result hashes compared",
        "M2-M6; exact hashes expected; >1% regression on designated proxies blocks pass until explained.",
        "END OF PREREGISTRATION (immutable after first launch)",
        "",
    ]
    return "\n".join(lines)


def run_launch(task: dict, args, cpu: int, sibling: int | None, out: Path) -> dict:
    w = task["workload"]
    label = task["binary"]
    binary = Path({"m2": args.m2_bin, "m3": args.m3_bin,
                   "m4": args.m4_bin, "m5": args.m5_bin,
                   "m6": args.m6_bin}[label])
    rev = {"m2": args.m2_rev, "m3": args.m3_rev,
           "m4": args.m4_rev, "m5": args.m5_rev,
           "m6": args.m6_rev}[label]
    phase_dir = task["phase"]
    linfo = (f"launch{task['launch_index']:02d}_"
             if task["launch_index"] is not None else "")
    mode = task.get("classification_mode")
    mode_suffix = ("_" + mode) if mode in ("fused", "separate") else ""
    rdir = out / "runs" / phase_dir / linfo / (
        f"{task['schedule_index']:03d}_{label}_{w['name']}_{w['count']}_"
        f"p{w['payload_bytes']}{mode_suffix}")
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
    if label in ("m3", "m4", "m5", "m6"):
        cmd += ["--source-revision", rev, "--protocol-tag", task["protocol_tag"]]
    if label in ("m5", "m6") and mode is not None:
        cmd += ["--classification-mode", mode]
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
        "classification_mode": mode,
        "warmup": task["warmup"], "repeats": task["repeats"],
        "command": cmd, "run_dir": str(rdir),
        "started_utc": utc_now(),
    }
    busy_before = cpu_busy_snapshot()
    meta["host_before"] = host_snapshot(cpu, sibling)
    t0 = time.monotonic()
    log_path = rdir / "run.log"
    with open(log_path, "w") as logf:
        proc = subprocess.run(cmd, stdout=logf, stderr=subprocess.STDOUT,
                              check=False)
    wall = time.monotonic() - t0
    busy_after = cpu_busy_snapshot()
    meta["host_after"] = host_snapshot(cpu, sibling)
    meta["elapsed_wall_seconds"] = round(wall, 3)
    meta["exit_code"] = proc.returncode
    meta["log_path"] = str(log_path)
    meta["target_cpu_busy_percent_during_launch"] = cpu_busy_delta(
        busy_before, busy_after, cpu)
    meta["smt_sibling_busy_percent_during_launch"] = cpu_busy_delta(
        busy_before, busy_after, sibling)
    bj = rdir / "benchmark.json"
    meta["benchmark_json"] = str(bj)
    valid = proc.returncode == 0 and bj.exists()
    if valid:
        try:
            data = json.loads(bj.read_text())
            cases = data.get("cases", [])
            meta["case_count"] = len(cases)
            meta["source_revision_reported"] = data.get("source_revision")
            meta["benchmark_classification_mode"] = data.get("classification_mode")
            env = data.get("environment", {})
            if isinstance(env.get("start"), dict):
                meta["effective_cpu_start"] = env["start"].get("effective_cpu")
                meta["effective_cpu_end"] = env.get("end", {}).get("effective_cpu")
                meta["governor_start"] = env["start"].get("governor")
                meta["governor_end"] = env.get("end", {}).get("governor")
                meta["frequency_khz_start"] = env["start"].get("frequency_khz")
                meta["frequency_khz_end"] = env["end"].get("frequency_khz")
                meta["env_loadavg_start"] = env["start"].get("loadavg")
                meta["env_loadavg_end"] = env.get("end", {}).get("loadavg")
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
            meta["case_strategy_names"] = [
                c.get("strategy", {}).get("name") for c in cases]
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
            elif label in ("m3", "m4", "m5", "m6") and meta.get("source_revision_reported") != rev:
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
    ap.add_argument("--m5-bin", required=True)
    ap.add_argument("--m6-bin", required=True)
    ap.add_argument("--m2-rev", default="9ea590373eac28e66941c6eb00a4ccb36e302de9")
    ap.add_argument("--m3-rev", default="fa85e6c92fb09bc7de01670b062ebc35e9bedb54")
    ap.add_argument("--m4-rev", default="7d2d9c53e24b5977ec0a226d4ab53beb9cf3e5d6")
    ap.add_argument("--m5-rev", default="d7ba87ab03ef7a268aa0a639da1fce7dcbbfc15d")
    ap.add_argument("--m6-rev", required=True)
    ap.add_argument("--build-flags",
                    default="-std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter")
    ap.add_argument("--cpu", default="auto")
    ap.add_argument("--seed", type=int, default=20261231)
    ap.add_argument("--schedule-seed", type=int, default=20270106)
    ap.add_argument("--max-memory-mb", type=int, default=1536)
    ap.add_argument("--principal-warmup", type=int, default=2)
    ap.add_argument("--principal-repeats", type=int, default=9)
    ap.add_argument("--scaling-launches", type=int, default=5)
    ap.add_argument("--scaling-warmup", type=int, default=2)
    ap.add_argument("--scaling-repeats", type=int, default=1)
    ap.add_argument("--radix-warmup", type=int, default=2)
    ap.add_argument("--radix-repeats", type=int, default=5)
    ap.add_argument("--classification-warmup", type=int, default=2)
    ap.add_argument("--classification-repeats", type=int, default=5)
    ap.add_argument("--write-prereg-only", action="store_true")
    ap.add_argument("--require-existing-prereg", action="store_true")
    args = ap.parse_args()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    bins = {"m2": args.m2_bin, "m3": args.m3_bin, "m4": args.m4_bin,
            "m5": args.m5_bin, "m6": args.m6_bin}
    hashes = {k: sha256_file(Path(v)) for k, v in bins.items()}
    sel_path = out / "cpu_selection.json"
    if sel_path.exists():
        selection = json.loads(sel_path.read_text())
        cpu = int(selection["selected_cpu"])
        sibling = selection.get("selected_sibling_cpu")
        if sibling is not None:
            sibling = int(sibling)
    else:
        if args.cpu == "auto":
            cpu, sibling, selection = choose_cpu()
        else:
            cpu, sibling, selection = choose_cpu(explicit=int(args.cpu))
        sel_path.write_text(json.dumps(selection, indent=2) + "\n")
    prereg = out / "m6-preregistration.txt"
    if args.require_existing_prereg:
        if not prereg.exists():
            print("missing existing preregistration", file=sys.stderr)
            return 2
    else:
        if prereg.exists():
            print("refusing to overwrite existing preregistration", file=sys.stderr)
            return 2
        prereg.write_text(prereg_text(args, cpu, sibling, selection, hashes))
    if args.write_prereg_only:
        print(f"preregistration written: {prereg}")
        return 0

    schedule = build_schedule(args)
    (out / "schedule.json").write_text(json.dumps({
        "schema_version": SCHEMA, "created_utc": utc_now(),
        "selected_cpu": cpu, "selected_sibling_cpu": sibling,
        "schedule_seed": args.schedule_seed, "tasks": schedule,
    }, indent=2) + "\n")
    env = {
        "schema_version": SCHEMA, "created_utc": utc_now(),
        "m2_rev": args.m2_rev, "m3_rev": args.m3_rev,
        "m4_rev": args.m4_rev, "m5_rev": args.m5_rev,
        "m6_rev": args.m6_rev,
        "m2_bin": args.m2_bin, "m2_sha256": hashes["m2"],
        "m3_bin": args.m3_bin, "m3_sha256": hashes["m3"],
        "m4_bin": args.m4_bin, "m4_sha256": hashes["m4"],
        "m5_bin": args.m5_bin, "m5_sha256": hashes["m5"],
        "m6_bin": args.m6_bin, "m6_sha256": hashes["m6"],
        "build_flags": args.build_flags,
        "compiler": subprocess.check_output(["g++", "--version"], text=True).splitlines()[0],
        "kernel": read_text("/proc/version"),
        "os": (Path("/etc/os-release").read_text().splitlines()[0]
               if Path("/etc/os-release").exists() else "unknown"),
        "lscpu": subprocess.check_output(["lscpu"], text=True, stderr=subprocess.DEVNULL),
        "cpu_selection": selection,
        "selected_cpu": cpu, "selected_sibling_cpu": sibling,
        "governor_before": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_governor"),
        "frequency_khz_before": read_text(f"/sys/devices/system/cpu/cpu{cpu}/cpufreq/scaling_cur_freq"),
        "loadavg_before": read_text("/proc/loadavg"),
    }
    (out / "environment.json").write_text(json.dumps(env, indent=2) + "\n")
    metas = []
    for task in schedule:
        meta = run_launch(task, args, cpu, sibling, out)
        metas.append(meta)
        mode = task.get("classification_mode")
        mode_tag = f" mode={mode}" if mode and mode != "auto" else ""
        print(f"[{task['schedule_index']:03d}/{len(schedule):03d}] "
              f"{task['phase']:26s} {task['binary']:2s}{mode_tag} "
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
