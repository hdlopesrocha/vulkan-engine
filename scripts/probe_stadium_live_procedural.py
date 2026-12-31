#!/usr/bin/env python3
"""Probe the live (non-flat) procedural shading path on the Football Stadium.

Launches no server itself; the wrapper starts the headless Maximum app WITHOUT
VULKAN_DISABLE_PROCEDURAL_SHADING and passes the server PID here. The probe
waits for contentReady, waits for the asynchronous procedural-shading pipeline
compile to publish + adopt a ready live variant, fail over to flat, timeout or
kill the process, then requests a render and records exact evidence.

Acceptance requires both the explicit adoption log line and the selected
procedural shader variant line; flat shading or a silent fallback is never
reported as live procedural success.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
import capture_football_stadium_views as base

VALIDATION_RE = re.compile(
    r"Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost|"
    r"terminate called|Segmentation fault|SIGSEGV")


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


def parse_renderer_log(text: str) -> dict:
    """Extract pipeline lifecycle evidence from captured server stdout."""
    info = {
        "procedural_shading_enabled": True,
        "compact_workaround_logged": False,
        "pipeline_queued": False,
        "compile_started": False,
        "compile_completed": False,
        "adoption_logged": False,
        "variant_selected_procedural": False,
        "variant_selected_flat": False,
        "pipeline_ready": False,
        "pipeline_failed": False,
        "fallback_flat": False,
        "live_mode": "",
        "adoption_line": "",
        "compile_start_line": "",
        "compile_complete_line": "",
        "variant_line": "",
        "failure_line": "",
        "compile_completed_ms": 0.0,
        "validation_errors": [],
    }
    for raw in text.splitlines():
        line = raw.strip()
        if VALIDATION_RE.search(line):
            info["validation_errors"].append(line)
        if "[OctreeRaymarchRenderer]" not in line:
            continue
        if "RADV Mesa 25.2.8 live-stadium workaround" in line:
            info["compact_workaround_logged"] = True
        if "procedural shading pipeline queued" in line:
            info["pipeline_queued"] = True
        if "compiling split shading pipeline" in line and "(procedural" in line:
            info["compile_started"] = True
            info["compile_start_line"] = line
        if "shading pipeline=" in line and "(procedural" in line:
            info["compile_completed"] = True
            info["compile_complete_line"] = line
            match = re.search(r"compiled in ([0-9.]+) ms", line)
            if match:
                info["compile_completed_ms"] = float(match.group(1))
        if "procedural shading pipeline adopted" in line:
            info["adoption_logged"] = True
            info["adoption_line"] = line
            match = re.search(r"live mode=([^,)\s]+)", line)
            if match:
                info["live_mode"] = match.group(1)
        if "procedural shading pipeline unavailable" in line or \
                "procedural shading pipeline asynchronous compile failed" in line or \
                "failed to queue asynchronous procedural shading pipeline" in line:
            info["pipeline_failed"] = True
            info["fallback_flat"] = True
            info["failure_line"] = line
        if "shader variant" in line and "shade=" in line:
            info["variant_line"] = line
            if "shade=procedural" in line:
                info["variant_selected_procedural"] = True
                match = re.search(r"live_mode=([^,\s]+)", line)
                if match:
                    info["live_mode"] = match.group(1)
            elif "shade=flat" in line:
                info["variant_selected_flat"] = True
    info["pipeline_ready"] = (
        not info["pipeline_failed"]
        and info["variant_selected_procedural"]
        and info["adoption_logged"]
        and info["live_mode"] not in ("", "flat")
    )
    return info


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
        "server_log": server_log,
        "flat_env_unset": os.environ.get(
            "VULKAN_DISABLE_PROCEDURAL_SHADING") is None,
        "scene_ready": False,
        "procedural_shading_enabled": True,
        "pipeline_queued": False,
        "compile_started": False,
        "compile_completed": False,
        "adoption_logged": False,
        "pipeline_ready": False,
        "pipeline_failed": False,
        "fallback_flat": False,
        "compact_workaround_logged": False,
        "live_mode": "",
        "pipeline_ready_line": "",
        "pipeline_adoption_line": "",
        "pipeline_compile_start_line": "",
        "pipeline_compile_complete_line": "",
        "pipeline_failure_line": "",
        "compile_wait_seconds": 0.0,
        "compile_seconds": 0.0,
        "adoption_seconds": 0.0,
        "render_requested": False,
        "render_ok": False,
        "live_frame_produced": False,
        "live_shading": False,
        "log_clean": False,
        "validation_errors": [],
        "error": "",
    }
    try:
        state = base.wait_ready(base_url, args.wait, args.server_pid)
        record["scene_ready"] = True
        record["scene"] = state.get("scene", {})
        record["render"] = state.get("render", {})
        compile_started = time.perf_counter()
        deadline = compile_started + args.compile_timeout
        compile_seconds = 0.0
        adoption_seconds = 0.0
        # The renderer queues the procedural shading pipeline asynchronously on
        # the first frame that requests it; flat stays bound until ready.
        while time.perf_counter() < deadline:
            if not process_alive(args.server_pid):
                info = parse_renderer_log(read_log_text(server_log))
                raise RuntimeError(
                    "server process exited/crashed while compiling the live "
                    "procedural shading pipeline (queued="
                    f"{info['pipeline_queued']}, compile_started="
                    f"{info['compile_started']}, compile_completed="
                    f"{info['compile_completed']}, adoption="
                    f"{info['adoption_logged']})")
            info = parse_renderer_log(read_log_text(server_log))
            now = time.perf_counter()
            record["procedural_shading_enabled"] = True
            record["compact_workaround_logged"] = info["compact_workaround_logged"]
            record["pipeline_queued"] = info["pipeline_queued"]
            record["compile_started"] = info["compile_started"]
            record["compile_completed"] = info["compile_completed"]
            record["adoption_logged"] = info["adoption_logged"]
            record["pipeline_ready"] = info["pipeline_ready"]
            record["pipeline_failed"] = info["pipeline_failed"]
            record["fallback_flat"] = info["fallback_flat"]
            record["live_mode"] = info["live_mode"]
            record["pipeline_ready_line"] = info["variant_line"]
            record["pipeline_adoption_line"] = info["adoption_line"]
            record["pipeline_compile_start_line"] = info["compile_start_line"]
            record["pipeline_compile_complete_line"] = info["compile_complete_line"]
            record["pipeline_failure_line"] = info["failure_line"]
            record["validation_errors"] = info["validation_errors"]
            if info["pipeline_failed"]:
                raise RuntimeError(
                    "live procedural shading pipeline failed "
                    "(fallback=flat): " + info["failure_line"])
            if info["pipeline_ready"]:
                if info["compile_completed"] and compile_seconds == 0.0:
                    compile_seconds = round(now - compile_started, 3)
                if adoption_seconds == 0.0:
                    adoption_seconds = round(now - compile_started, 3)
                break
            record["compile_wait_seconds"] = round(now - compile_started, 3)
            time.sleep(2.0)
        else:
            info = parse_renderer_log(read_log_text(server_log))
            phase = "queued-but-not-started"
            if info["compile_started"] and not info["compile_completed"]:
                phase = "compile-started-not-completed"
            elif info["compile_completed"] and not info["adoption_logged"]:
                phase = "compiled-not-adopted"
            elif info["variant_selected_procedural"] and not info["adoption_logged"]:
                phase = "variant-selected-without-adoption"
            raise RuntimeError(
                f"timed out after {args.compile_timeout:.0f}s waiting for the "
                f"live procedural shading pipeline (phase={phase})")
        if not record["pipeline_ready"]:
            raise RuntimeError(
                "live procedural shading pipeline ready without confirmed "
                "adoption/live variant selection")
        record["compile_wait_seconds"] = round(
            time.perf_counter() - compile_started, 3)
        info = parse_renderer_log(read_log_text(server_log))
        record["pipeline_compile_start_line"] = info["compile_start_line"]
        record["pipeline_compile_complete_line"] = info["compile_complete_line"]
        if info.get("compile_completed_ms", 0.0) > 0.0:
            compile_seconds = round(info["compile_completed_ms"] / 1000.0, 3)
        record["compile_seconds"] = compile_seconds
        record["adoption_seconds"] = adoption_seconds
        # Preview a settled live-shaded frame after adoption.
        time.sleep(3.0)
        if not process_alive(args.server_pid):
            raise RuntimeError(
                "server process exited/crashed after publishing the live "
                "procedural shading pipeline")
        info = parse_renderer_log(read_log_text(server_log))
        if info["validation_errors"]:
            raise RuntimeError(
                "Vulkan validation/device error before live render: "
                + info["validation_errors"][0])
        record["render_requested"] = True
        png = os.path.join(args.out, "live_procedural.png")
        info_render = base.render(base_url, png, (0, 11, 104), (0, 4, 74), 58,
                                  args.timeout)
        record["render_info"] = info_render
        record["render_ok"] = True
        record["live_frame_produced"] = info_render.get("bytes", 0) > 1024
        time.sleep(1.0)
        if not process_alive(args.server_pid):
            raise RuntimeError(
                "server process exited/crashed during the live procedural "
                "render")
        final_info = parse_renderer_log(read_log_text(server_log))
        record["validation_errors"] = final_info["validation_errors"]
        record["log_clean"] = not final_info["validation_errors"]
        if not record["log_clean"]:
            raise RuntimeError(
                "Vulkan validation/device error in live render log: "
                + final_info["validation_errors"][0])
        record["live_shading"] = (
            record["pipeline_ready"]
            and record["adoption_logged"]
            and record["render_ok"]
            and record["live_frame_produced"]
            and record["live_mode"] not in ("", "flat")
            and record["log_clean"]
        )
        if not record["live_shading"]:
            raise RuntimeError("live procedural shading criteria not met")
        print(f"live procedural probe render OK: {info_render}", flush=True)
    except BaseException as exc:  # noqa: BLE001 - record exact blocker
        record["error"] = f"{type(exc).__name__}: {exc}"
        print(f"live procedural probe failed: {record['error']}", flush=True)
    with open(os.path.join(args.out, "probe.json"), "w", encoding="utf-8") as fh:
        json.dump(record, fh, indent=2)
        fh.write("\n")
    return 0 if record["live_shading"] and record["render_ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
