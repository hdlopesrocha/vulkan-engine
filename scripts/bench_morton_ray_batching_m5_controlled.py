#!/usr/bin/env python3
"""Controlled four-version M2/M3/M4/M5 CPU benchmark orchestrator for M5.

Runs exact committed M2, M3, M4 and M5 binaries under one preregistered
pinned-CPU interleaved schedule on a verified physical core (SMT sibling
monitored), plus separated M3/M4/M5 supplementary Radix 8/11/16/adaptive and
M5-only fused-vs-separate compact-key classification matrices. CPU-only
algorithmic measurements; no GPU claims.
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

SCHEMA = "m5-cpu-gate-c-refinement-v1"
VERSIONS = ["m2", "m3", "m4", "m5"]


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


def rss_kb() -> int:
    try:
        for line in Path("/proc/self/status").read_text().splitlines():
            if line.startswith("VmRSS:"):
                return int(line.split()[1])
    except (OSError, ValueError):
        pass
    return 0


def choose_cpu(sample_seconds: float = 2.0, explicit: int | None = None):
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
        cores.append({
            "siblings": list(sibs),
            "members": members,
            "max_sibling_busy_percent": round(max(vals), 2) if vals else 0.0,
            "sum_sibling_busy_percent": round(sum(vals), 2),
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
        selection_kind = "lowest_max_smt_sibling_busy_physical_core_over_2s_sample"
    sibling = topo[chosen]["sibling_cpu"]
    sib_verified = bool(
        sibling is not None and
        topo[chosen]["core_id"] != "" and
        topo[chosen]["core_id"] == topo.get(sibling, {}).get("core_id") and
        sibling in topo[chosen]["siblings"])
    selection = {
        "selection": selection_kind,
        "sample_seconds": sample_seconds,
        "per_cpu_busy_percent": {str(k): round(v, 2) for k, v in sorted(util.items())},
        "topology": {str(k): v for k, v in sorted(topo.items())},
        "physical_cores": cores,
        "selected_core": selected_core,
        "selected_cpu": chosen,
        "selected_cpu_siblings": topo[chosen]["siblings"],
        "selected_sibling_cpu": sibling,
        "smt_siblings_verified": sib_verified,
        "true_isolated_core_available": False,
        "isolation_note": "No offline/IRQ-isolated logical CPU is reserved on this shared host; the least-active physical SMT pair was selected, sibling topology was verified, and target/sibling utilization is recorded before/after every launch. No governor/frequency/affinity privilege changes were made.",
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
                "protocol_tag": "m5-principal", "workload": w,
                "classification_mode": "auto" if label == "m5" else None,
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
                    "protocol_tag": f"m5-scaling-launch{launch}",
                    "workload": w,
                    "classification_mode": "auto" if label == "m5" else None,
                    "warmup": args.scaling_warmup,
                    "repeats": args.scaling_repeats,
                })
                idx += 1
    # Supplementary Radix 8/11/16 + adaptive matrix: M3/M4/M5 only, --extras.
    radix_workloads = [
        ("mixed", 1_000_000), ("mixed", 4_000_000),
        ("secondary_coherent", 1_000_000),
        ("secondary_coherent", 4_000_000)]
    for pair_pos, (ds, count) in enumerate(radix_workloads):
        w = {"name": ds, "count": count, "rays_override": count,
             "payload_bytes": 0}
        vers = ["m3", "m4", "m5"]
        start = pair_pos % len(vers)
        order_v = [vers[(start + j) % len(vers)] for j in range(len(vers))]
        for label in order_v:
            tasks.append({
                "schedule_index": idx, "phase": "radix_supplementary",
                "launch_index": None, "binary": label,
                "protocol_tag": "m5-radix-supplementary",
                "workload": w, "extras": True,
                "classification_mode": "auto" if label == "m5" else None,
                "warmup": args.supplementary_warmup,
                "repeats": args.supplementary_repeats,
            })
            idx += 1
    # M5-only fused-vs-separate compact-key classification comparison.
    class_workloads = [
        ("mixed", 1_000_000, 0), ("mixed", 4_000_000, 0),
        ("secondary_coherent", 1_000_000, 96),
        ("secondary_coherent", 4_000_000, 96)]
    for pair_pos, (ds, count, payload) in enumerate(class_workloads):
        w = {"name": ds, "count": count, "rays_override": count,
             "payload_bytes": payload}
        modes = ["fused", "separate"] if pair_pos % 2 == 0 else ["separate", "fused"]
        for mode in modes:
            tasks.append({
                "schedule_index": idx, "phase": "classification_supplementary",
                "launch_index": None, "binary": "m5",
                "protocol_tag": f"m5-classification-{mode}",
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
        "M5 PREREGISTRATION (written before the first controlled launch)",
        f"created_utc={utc_now()}",
        f"benchmark_schema={SCHEMA}",
        "generator_version=raygen-v1 (unchanged from M2/M3/M4)",
        f"m2_revision={args.m2_rev}",
        f"m3_revision={args.m3_rev}",
        f"m4_revision={args.m4_rev}",
        f"m5_revision={args.m5_rev}",
        f"m2_binary={args.m2_bin} sha256={hashes['m2']}",
        f"m3_binary={args.m3_bin} sha256={hashes['m3']}",
        f"m4_binary={args.m4_bin} sha256={hashes['m4']}",
        f"m5_binary={args.m5_bin} sha256={hashes['m5']}",
        f"build_flags={args.build_flags}",
        f"seed={args.seed} schedule_seed={args.schedule_seed}",
        f"max_memory_mb={args.max_memory_mb}",
        "",
        "AFFINITY / SMT / HOST POLICY (preregistered)",
        "Physical SMT topology is read from /sys/devices/system/cpu/*/topology;",
        "a 2 s /proc/stat busy sample selects the physical core with the lowest",
        "max(sibling busy), then the least-busy logical CPU in that pair (tie lowest CPU).",
        "Every M2/M3/M4/M5 launch is pinned with taskset -c <cpu>; binary-reported effective",
        "affinity/CPU, sibling topology, governor, target/sibling frequency, loadavg and",
        "all-core /proc/stat snapshots are recorded before and after every launch; target",
        "and SMT-sibling utilization during each launch are derived from those snapshots.",
        "No truly offline-isolated CPU exists on this shared host; that is documented and the",
        "least-active verified SMT pair is used. Governor/frequency/affinity never changed;",
        "no privilege escalation.",
        f"selected_cpu={cpu} selected_smt_sibling={sibling} smt_siblings_verified={selection.get('smt_siblings_verified')}",
        f"true_isolated_core_available={selection.get('true_isolated_core_available')}",
        f"cpu_selection={json.dumps(selection, sort_keys=True)}",
        "",
        "FOUR-VERSION PRINCIPAL MATRIX (same workloads/seeds/boundaries all versions)",
        f"warmup={args.principal_warmup} unmeasured; repeats={args.principal_repeats} measured per launch",
        "Deterministic shuffled workload order; M2/M3/M4/M5 execution order rotated per workload.",
        "M5-auto classification policy: separate compact-key classification for global non-bucket paths;",
        "fused direct-field classification for bucket/group paths (S1 tiles, S4 tile-local, S5).",
    ]
    for x in w:
        lines.append(f"  - {x['name']}:{x['count']}:p{x['payload_bytes']}")
    lines += [
        "",
        "SCALING REPLICATION",
        f"mixed payload0 counts=1000000,4000000; {args.scaling_launches} independent process launches "
        f"per version; warmup={args.scaling_warmup} repeats={args.scaling_repeats}; rotated M2/M3/M4/M5 order.",
        "",
        "SUPPLEMENTARY RADIX MATRIX (separate, not part of matched Gate C)",
        "--extras for M3/M4/M5 only on mixed/secondary_coherent 1M/4M payload0; "
        f"warmup={args.supplementary_warmup} repeats={args.supplementary_repeats}; "
        "compares radix8/11/16/adaptive; M2 lacks Radix16/adaptive and is not mixed in.",
        "",
        "SUPPLEMENTARY M5 FUSED-VS-SEPARATE CLASSIFICATION MATRIX (separate, not Gate C)",
        "M5 only on mixed p0 1M/4M and secondary_coherent p96 1M/4M, identical strategies,",
        f"warmup={args.classification_warmup} repeats={args.classification_repeats}; "
        "fused vs separate compact-key classification hashes must match exactly.",
        "",
        "EXCLUSION CRITERIA (preregistered, symmetric across versions)",
        "- A launch is technically invalid only for nonzero exit, missing/invalid benchmark.json,",
        "  zero cases, validation/determinism failure, effective CPU/affinity mismatch, or",
        "  M3/M4/M5 reported source-revision mismatch.",
        "- Slow or host-noisy VALID launches are NEVER excluded from medians, ratios or Gate C;",
        "  all raw data is retained. No per-performance-run rerun-for-pass exists.",
        "- If a technical invalidity occurs, raw data is retained; the controlled matrix is reported",
        "  incomplete unless a separately documented symmetric rerun of affected workload/version",
        "  slots is performed and retained with the raw failure.",
        "",
        "GATE C STRICT PREREGISTERED FORMULA (threshold unchanged 5.0)",
        "- For every matched non-S0 workload/strategy with both 1M+4M principal medians,",
        "  M5 R_total = median_total(4M)/median_total(1M) <= 5.0. EVERY applicable row must pass.",
        "- Every applicable M5 4M strategy median total <= 1200 ms.",
        "- At least one M5 1M non-S0 config median total <= 250 ms AND non-sort",
        "  (keygen+classify+compact+reconstruct) <= 100 ms.",
        "- Correctness/determinism, grouping no >1% designated-proxy regression, Gate D memory pass,",
        "  valid/repeatable controlled runs, and all applicable workload/stage ratios reported.",
        "- One failing row = Gate C FAIL; do not exclude payload96 S4, average away, change denominator,",
        "  generator, seed, or measurement boundaries. M2/M3/M4 results are reported context.",
        "",
        "GATE D MEMORY",
        "Max 512 bytes/ray for applicable >=1M non-S0 workloads; 1536 MiB guarded budget;",
        "actual vector allocation/used, RSS/HWM, conservative pre-allocation estimate/skip-before-alloc.",
        "",
        "DISPERSION / HOST-NOISE / SPIKE CRITERIA (preregistered)",
        "- Per-launch dispersion check on every M5 principal non-S0 case: flag if",
        "  stddev_ms/median_ms > 0.12 OR (max_ms-min_ms)/median_ms > 0.40 (stddev + min-max).",
        "- Host-load/spike check on every M5 principal launch: flag if loadavg1 before/after > 8.0",
        "  OR SMT-sibling busy percent during launch > 15.0%.",
        "- If ANY M5 principal launch/case triggers a dispersion or host/spike flag, strict Gate C",
        "  cannot be declared PASS under repeatable measurement even if every ratio <=5.0; the",
        "  threshold-passing outcome is PASS WITH LIMITATIONS with all raw/flagged launches retained.",
        "- Noise/outlier flags never remove data or change medians; they only constrain the verdict.",
        "",
        "CORRECTNESS/GROUPING",
        "Full M2+M3+M4 correctness suite plus M5 direct-field/fused-vs-separate/S5/adaptive tests;",
        "normal + ASan/UBSan; benchmark validation/determinism; canonical Morton unchanged/passing.",
        "Grouping metrics/order/mapping/result hashes compared M2/M3/M4/M5; exact semantics expected;",
        ">1% regression on designated proxies blocks pass until explained.",
        "END OF PREREGISTRATION (immutable after first launch)",
        "",
    ]
    return "\n".join(lines)


def run_launch(task: dict, args, cpu: int, sibling: int | None, out: Path) -> dict:
    w = task["workload"]
    label = task["binary"]
    binary = Path({"m2": args.m2_bin, "m3": args.m3_bin,
                   "m4": args.m4_bin, "m5": args.m5_bin}[label])
    rev = {"m2": args.m2_rev, "m3": args.m3_rev,
           "m4": args.m4_rev, "m5": args.m5_rev}[label]
    phase_dir = task["phase"]
    linfo = (f"launch{task['launch_index']:02d}_"
             if task["launch_index"] is not None else "")
    mode_suffix = ""
    if task.get("classification_mode") in ("fused", "separate"):
        mode_suffix = "_" + task["classification_mode"]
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
    if label in ("m3", "m4", "m5"):
        cmd += ["--source-revision", rev, "--protocol-tag", task["protocol_tag"]]
    if label == "m5" and task.get("classification_mode") is not None:
        cmd += ["--classification-mode", task["classification_mode"]]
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
        "classification_mode": task.get("classification_mode"),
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
            elif label in ("m3", "m4", "m5") and meta.get("source_revision_reported") != rev:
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
    ap.add_argument("--m2-rev", default="9ea590373eac28e66941c6eb00a4ccb36e302de9")
    ap.add_argument("--m3-rev", default="fa85e6c92fb09bc7de01670b062ebc35e9bedb54")
    ap.add_argument("--m4-rev", default="7d2d9c53e24b5977ec0a226d4ab53beb9cf3e5d6")
    ap.add_argument("--m5-rev", required=True)
    ap.add_argument("--build-flags",
                    default="-std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter")
    ap.add_argument("--cpu", default="auto")
    ap.add_argument("--seed", type=int, default=20261231)
    ap.add_argument("--schedule-seed", type=int, default=20270105)
    ap.add_argument("--max-memory-mb", type=int, default=1536)
    ap.add_argument("--principal-warmup", type=int, default=2)
    ap.add_argument("--principal-repeats", type=int, default=9)
    ap.add_argument("--scaling-launches", type=int, default=5)
    ap.add_argument("--scaling-warmup", type=int, default=2)
    ap.add_argument("--scaling-repeats", type=int, default=1)
    ap.add_argument("--supplementary-warmup", type=int, default=2)
    ap.add_argument("--supplementary-repeats", type=int, default=9)
    ap.add_argument("--classification-warmup", type=int, default=2)
    ap.add_argument("--classification-repeats", type=int, default=5)
    ap.add_argument("--write-prereg-only", action="store_true")
    ap.add_argument("--require-existing-prereg", action="store_true")
    args = ap.parse_args()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    bins = {"m2": args.m2_bin, "m3": args.m3_bin,
            "m4": args.m4_bin, "m5": args.m5_bin}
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
    prereg = out / "m5-preregistration.txt"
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
        "m2_bin": args.m2_bin, "m2_sha256": hashes["m2"],
        "m3_bin": args.m3_bin, "m3_sha256": hashes["m3"],
        "m4_bin": args.m4_bin, "m4_sha256": hashes["m4"],
        "m5_bin": args.m5_bin, "m5_sha256": hashes["m5"],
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
