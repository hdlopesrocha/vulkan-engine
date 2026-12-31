#!/usr/bin/env python3
"""Probe the live (non-flat) procedural shading path on the Football Stadium.

Launches no server itself; run_stadium_live_procedural_probe.sh starts the
headless Maximum app without VULKAN_DISABLE_PROCEDURAL_SHADING and passes the
server PID here. The probe waits for contentReady, waits for the asynchronous
procedural-shading pipeline compile to either publish a ready variant, fail
over to flat, or kill the process, then requests a render and records exact
evidence under logs/stadium-material-correction/live/.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
import capture_football_stadium_views as base


def process_alive(pid: int | None) -> bool:
    if pid is None:
        return True
    try:
        with open(f"/proc/{pid}/stat", "r", encoding="utf-8") as handle:
            fields = handle.read().split()
        return len(fields) > 2 and fields[2] != "Z"
    except FileNotFoundError:
        return False


def read_log_text(path: str) -> str:
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as handle:
            return handle.read()
    except FileNotFoundError:
        return ""


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--url", default="http://127.0.0.1:8102")
    parser.add_argument("--out", required=True)
    parser.add_argument("--wait", type=float, default=1800.0)
    parser.add_argument("--timeout", type=float, default=300.0)
    parser.add_argument("--compile-timeout", type=float, default=900.0)
    parser.add_argument("--server-pid", type=int, default=None)
    parser.add_argument("--server-log", default=None)
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    server_log = args.server_log or os.path.join(args.out, "server.log")
    base_url = args.url.rstrip("/")
    record = {
        "mode": "live-procedural",
        "url": base_url,
        "server_pid": args.server_pid,
        "flat_env_unset": True,
        "scene_ready": False,
        "pipeline_ready": False,
        "pipeline_failed": False,
        "pipeline_ready_line": "",
        "pipeline_failure_line": "",
        "compile_wait_seconds": 0.0,
        "render_requested": False,
        "render_ok": False,
        "live_shading": False,
        "error": "",
    }
    try:
        state = base.wait_ready(base_url, args.wait, args.server_pid)
        record["scene_ready"] = True
        record["scene"] = state.get("scene", {})
        record["render"] = state.get("render", {})
        compile_started = time.perf_counter()
        deadline = compile_started + args.compile_timeout
        # The renderer queues the procedural shading pipeline asynchronously on
        # the first frame that requests it; flat stays bound until ready.
        while time.perf_counter() < deadline:
            if not process_alive(args.server_pid):
                raise RuntimeError(
                    "server process exited/crashed while compiling the live "
                    "procedural shading pipeline")
            log_text = read_log_text(server_log)
            for line in log_text.splitlines():
                if ("[OctreeRaymarchRenderer] shader variant" in line
                        and "shade=procedural" in line
                        and "trace=" in line):
                    record["pipeline_ready"] = True
                    record["pipeline_ready_line"] = line.strip()
                    break
                if ("procedural shading pipeline unavailable" in line
                        or "procedural shading pipeline asynchronous compile failed"
                        in line
                        or "failed to queue asynchronous procedural shading "
                           "pipeline" in line):
                    record["pipeline_failed"] = True
                    record["pipeline_failure_line"] = line.strip()
                    break
            record["compile_wait_seconds"] = round(
                time.perf_counter() - compile_started, 3)
            if record["pipeline_ready"] or record["pipeline_failed"]:
                break
            time.sleep(2.0)
        if not record["pipeline_ready"]:
            if record["pipeline_failed"]:
                raise RuntimeError(
                    "live procedural shading pipeline failed: "
                    + record["pipeline_failure_line"])
            raise RuntimeError(
                f"timed out after {args.compile_timeout:.0f}s waiting for the "
                "live procedural shading pipeline")
        # Preview a settled live-shaded frame after adoption.
        time.sleep(3.0)
        if not process_alive(args.server_pid):
            raise RuntimeError(
                "server process exited/crashed after publishing the live "
                "procedural shading pipeline")
        record["render_requested"] = True
        png = os.path.join(args.out, "live_procedural.png")
        info = base.render(base_url, png, (0, 11, 104), (0, 4, 74), 58,
                           args.timeout)
        record["render_ok"] = True
        record["live_shading"] = True
        record["render_info"] = info
        print(f"live procedural probe render OK: {info}", flush=True)
    except BaseException as exc:  # noqa: BLE001 - record exact blocker
        record["error"] = f"{type(exc).__name__}: {exc}"
        print(f"live procedural probe failed: {record['error']}", flush=True)
    with open(os.path.join(args.out, "probe.json"), "w", encoding="utf-8") as fh:
        json.dump(record, fh, indent=2)
        fh.write("\n")
    return 0 if record["live_shading"] and record["render_ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
