#!/usr/bin/env python3
"""Task G/H production GPU validation/capture/benchmark driver.

Starts the real debug app headlessly at Maximum quality, optionally with the
opt-in Task F/G progressive validation driver, waits for the requested
stage/revision, captures a fixed-camera frame through the agent /render API or
runs a clean-exit GPU timestamp benchmark, and writes the full app log plus a
JSON metadata record. Run under the shared build/GPU flock.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import signal
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "bin")


def free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def http_json(url: str, timeout: float = 30.0):
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return json.load(response)


def http_bytes(url: str, timeout: float = 180.0) -> bytes:
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return response.read()


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_log(path: str) -> str:
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as handle:
            return handle.read()
    except OSError:
        return ""


TASK_G_STAGE_RE = re.compile(
    r"\[Task G\] stage=(\S+) step=(\d+) total=(\d+) nodes=(\d+) roots=(\d+) "
    r"version=(\d+):(\d+) publicationSeq=(\d+) sourceEpoch=(\d+) "
    r"sourceSnapshot=(\d+) retired=(\d+)"
)
TASK_F_PUBLISH_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] Task F progressive GPU published "
    r"version=(\d+):(\d+) publicationSeq=(\d+) sourceEpoch=(\d+) "
    r"nodes=(\d+) roots=(\d+) plan=(\w+) changedBytes=(\d+) "
    r"avoidedBytes=(\d+) ops=(\d+) retired=(\d+)"
    r"(?: publishMs=([0-9.]+))?(?: tableHash=([0-9a-f]+))?"
)
TASK_G_SLOT_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] Task G frame slot=(\d+) revision=(\d+) "
    r"publicationSeq=(\d+) sourceEpoch=(\d+) nodes=(\d+) roots=(\d+) "
    r"tableRev=(\d+):(\d+)(?: bindMs=([0-9.]+))?"
)
FULL_REV_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] revision (\d+) shared: (\d+) nodes, (\d+) roots,"
    r".*?upload=([a-z-]+) ([0-9.]+) ms(?:.*?hash=([0-9a-f]+))?"
)
BENCH_RE = re.compile(r"\[Bench\] frames=(\d+) (.*)$", re.MULTILINE)
TASK_G_BENCH_RE = re.compile(r"\[Task G Bench\] stage=(\S+) (.*)$", re.MULTILINE)
TASK_G_BATCH_RE = re.compile(
    r"\[Task G\] refinementBatch steps=(\d+) captureMs=([0-9.]+) "
    r"applyMs=([0-9.]+) nodes=(\d+)")
TASK_G_INVALIDATION_RE = re.compile(
    r"\[Task G\] invalidation cycle=(\d+)/(\d+)")
TASK_F_SOURCE_INVALIDATION_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] Task F source invalidation epoch=(\d+) "
    r"cancelledPending=(\d+) retired=(\d+)")
RELEASED_REVISION_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] revision (\d+) released"
    r"(?: publicationSeq=(\d+) sourceEpoch=(\d+) nodes=(\d+))?")


def parse_log(path: str) -> dict:
    text = read_log(path)
    stages = [m.groups() for m in TASK_G_STAGE_RE.finditer(text)]
    task_f = [m.groups() for m in TASK_F_PUBLISH_RE.finditer(text)]
    slots = [m.groups() for m in TASK_G_SLOT_RE.finditer(text)]
    revisions = [m.groups() for m in FULL_REV_RE.finditer(text)]
    bench = {}
    for match in BENCH_RE.finditer(text):
        values = {"frames": int(match.group(1))}
        for token in match.group(2).split():
            if "=" not in token:
                continue
            key, value = token.split("=", 1)
            try:
                values[key] = float(value)
            except ValueError:
                values[key] = value
        bench = values
    task_g_bench = {}
    for match in TASK_G_BENCH_RE.finditer(text):
        values = {"stage": match.group(1)}
        for token in match.group(2).split():
            if "=" not in token:
                continue
            key, value = token.split("=", 1)
            try:
                values[key] = float(value)
            except ValueError:
                values[key] = value
        task_g_bench = values
    task_g_batches = [
        {"steps": int(m.group(1)), "capture_ms": float(m.group(2)),
         "apply_ms": float(m.group(3)), "nodes": int(m.group(4))}
        for m in TASK_G_BATCH_RE.finditer(text)]
    task_g_invalidations = [
        {"cycle": int(m.group(1)), "total": int(m.group(2))}
        for m in TASK_G_INVALIDATION_RE.finditer(text)]
    task_f_source_invalidations = [
        {"epoch": int(m.group(1)), "cancelled_pending": int(m.group(2)),
         "retired": int(m.group(3))}
        for m in TASK_F_SOURCE_INVALIDATION_RE.finditer(text)]
    released_revisions = [
        {
            "version": int(m.group(1)),
            "publication_sequence":
                int(m.group(2)) if m.group(2) is not None else None,
            "source_epoch": int(m.group(3)) if m.group(3) is not None else None,
            "nodes": int(m.group(4)) if m.group(4) is not None else None,
        }
        for m in RELEASED_REVISION_RE.finditer(text)]
    validation_lines = [
        line for line in text.splitlines()
        if any(tag in line for tag in (
            "Validation Error", "VUID-", "VK_ERROR_DEVICE_LOST",
            "DEVICE_LOST", "Device lost", "device lost",
            "validation layer", "Validation layer"))
    ]
    pipeline_lines = [
        line for line in text.splitlines()
        if any(tag in line for tag in (
            "compiled in", "pipeline cache", "Pipeline cache",
            "starting cold", "No pipeline cache", "Created pipeline cache",
            "pipeline variant", "PipelineManager", "pipeline library"))
    ]
    return {
        "task_g_stages": [
            {
                "stage": s[0], "step": int(s[1]), "total": int(s[2]),
                "nodes": int(s[3]), "roots": int(s[4]),
                "version": f"{s[5]}:{s[6]}",
                "publication_sequence": int(s[7]),
                "source_epoch": int(s[8]), "source_snapshot": int(s[9]),
                "retired": int(s[10]),
            } for s in stages],
        "task_f_publishes": [
            {
                "version": f"{p[0]}:{p[1]}",
                "publication_sequence": int(p[2]),
                "source_epoch": int(p[3]), "nodes": int(p[4]),
                "roots": int(p[5]), "plan": p[6],
                "changed_bytes": int(p[7]), "avoided_bytes": int(p[8]),
                "ops": int(p[9]), "retired": int(p[10]),
                "publish_ms": float(p[11]) if p[11] is not None else None,
                "table_hash": p[12] if p[12] is not None else None,
            } for p in task_f],
        "task_g_slot_bindings": [
            {
                "slot": int(s[0]), "revision": int(s[1]),
                "publication_sequence": int(s[2]),
                "source_epoch": int(s[3]), "nodes": int(s[4]),
                "roots": int(s[5]), "table_revision": f"{s[6]}:{s[7]}",
                "bind_ms": float(s[8]) if s[8] is not None else None,
            } for s in slots],
        "full_table_revisions": [
            {
                "version": int(r[0]), "nodes": int(r[1]), "roots": int(r[2]),
                "upload": r[3], "ms": float(r[4]),
                "table_hash": r[5] if r[5] is not None else None,
            } for r in revisions],
        "bench": bench,
        "task_g_bench": task_g_bench,
        "task_g_batches": task_g_batches,
        "task_g_invalidations": task_g_invalidations,
        "task_f_source_invalidations": task_f_source_invalidations,
        "released_revisions": released_revisions,
        "validation_lines": validation_lines,
        "pipeline_lines": pipeline_lines,
    }


def wait_for_log(path: str, predicate, timeout: float, what: str):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        text = read_log(path)
        if predicate(text):
            return text
        time.sleep(0.1)
    raise RuntimeError(f"timeout waiting for {what} in {path}")


def sample_camera(port: int, samples: list, last) -> object:
    try:
        state = http_json(f"http://127.0.0.1:{port}/state", 1.5)
    except Exception:
        return last
    camera = state.get("camera") or {}
    key = (
        tuple(round(float(v), 4) for v in camera.get("position", [])),
        tuple(round(float(v), 4) for v in camera.get("orientation", [])),
    )
    if key != last:
        samples.append({
            "t": round(time.monotonic(), 4),
            "position": camera.get("position"),
            "orientation": camera.get("orientation"),
            "forward": camera.get("forward"),
        })
        return key
    return last


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--scene", default="test.vkscene")
    parser.add_argument("--runtime-dir", default=os.environ.get("TASK_G_RUNTIME_DIR", BIN),
                        help="directory containing app + shaders + assets (isolated snapshot)")
    parser.add_argument("--mode", choices=["full", "progressive"], default="progressive")
    parser.add_argument("--stage", default="converged",
                        help="initial|first|intermediate|further|converged")
    parser.add_argument("--invalidate", action="store_true")
    parser.add_argument("--invalidate-cycles", type=int, default=1)
    parser.add_argument("--publish-chunk", type=int, default=0)
    parser.add_argument("--sample-camera", action="store_true",
                        help="poll /state during run and record camera samples")
    parser.add_argument("--out-dir", default=os.path.join(
        ROOT, "logs", "camera-prioritized-morton", "task-h"))
    parser.add_argument("--name", required=True)
    parser.add_argument("--pos")
    parser.add_argument("--target")
    parser.add_argument("--fov")
    parser.add_argument("--bench-frames", type=int, default=0)
    parser.add_argument("--settle-seconds", type=float, default=1.5)
    parser.add_argument("--timeout", type=float, default=180.0)
    parser.add_argument("--max-steps", type=int, default=0)
    args = parser.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    port = free_port()
    log_path = os.path.join(args.out_dir, f"{args.name}.log")
    metadata_path = os.path.join(args.out_dir, f"{args.name}.json")
    env = os.environ.copy()
    env.update({
        "VULKAN_GRAPHICS_QUALITY": "maximum",
        "VULKAN_HIDE_WINDOW": "1",
        "VULKAN_HIDE_UI": "1",
        "VULKAN_BENCH_REPORT": "1",
        "VULKAN_OCTREE_PUBLISH_HASH": "1",
        "VULKAN_SERVE": "1",
        "VULKAN_SERVE_PORT": str(port),
    })
    if args.bench_frames > 0:
        env.pop("VULKAN_BENCH_EXIT_AFTER", None)
        env["VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_BENCH_FRAMES"] = str(args.bench_frames)
        env["VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_BENCH_WARMUP"] = str(max(1, min(16, args.bench_frames // 3)))
    if args.mode == "progressive":
        env.update({
            "VULKAN_PROGRESSIVE_GPU_STREAMING": "1",
            "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST": "1",
            "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE": args.stage,
        })
        if args.invalidate:
            env["VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_INVALIDATE"] = "1"
            env["VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_INVALIDATE_CYCLES"] = str(
                max(1, args.invalidate_cycles))
        if args.publish_chunk > 0:
            env["VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_PUBLISH_CHUNK"] = str(
                args.publish_chunk)
        if args.max_steps > 0:
            env["VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_MAX_STEPS"] = str(args.max_steps)
    else:
        for key in ("VULKAN_PROGRESSIVE_GPU_STREAMING",
                    "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST",
                    "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE",
                    "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_INVALIDATE"):
            env.pop(key, None)
    if args.bench_frames <= 0:
        env.pop("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_BENCH_FRAMES", None)
        env.pop("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_BENCH_WARMUP", None)

    runtime_dir = os.path.abspath(args.runtime_dir)
    cmd = [os.path.join(runtime_dir, "app"), f"--serve={port}", "--headless", "--local",
           "--scene", os.path.join("assets", "scenes", args.scene)]
    log_handle = open(log_path, "wb")
    process = subprocess.Popen(cmd, cwd=runtime_dir, env=env, stdout=log_handle,
                               stderr=subprocess.STDOUT)
    record = {
        "scene": args.scene, "mode": args.mode, "stage": args.stage,
        "invalidate": args.invalidate, "name": args.name,
        "log": log_path, "command": cmd,
        "scene_environment": {k: v for k, v in env.items()
                              if k.startswith("VULKAN_")},
        "progressive_env": {k: v for k, v in env.items()
                            if k.startswith("VULKAN_PROGRESSIVE")},
    }
    camera_samples = []
    camera_last = None
    status = 0
    try:
        if args.bench_frames > 0:
            deadline = time.monotonic() + args.timeout
            while process.poll() is None:
                if time.monotonic() >= deadline:
                    raise RuntimeError("benchmark timeout")
                if args.sample_camera:
                    camera_last = sample_camera(port, camera_samples,
                                                camera_last)
                time.sleep(0.08)
            if process.returncode != 0:
                raise RuntimeError(f"app benchmark exited {process.returncode}")
            if args.sample_camera:
                record["camera_samples"] = camera_samples
        else:
            deadline = time.monotonic() + args.timeout
            ready = False
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise RuntimeError(f"app exited early with {process.returncode}")
                try:
                    state = http_json(f"http://127.0.0.1:{port}/state", 3.0)
                except Exception:
                    state = None
                if args.sample_camera:
                    camera_last = sample_camera(port, camera_samples,
                                                camera_last)
                if state and (state.get("scene") or {}).get("contentReady", False):
                    ready = True
                    break
                time.sleep(0.15)
            if not ready:
                raise RuntimeError("timeout waiting for contentReady")
            if args.mode == "progressive":
                token = f"[Task G] stage={args.stage} "
                cycles = max(1, args.invalidate_cycles) if args.invalidate else 0
                if args.invalidate and args.stage == "converged":
                    # Multi-cycle invalidation logs a fresh base and a new
                    # converged stage for every cycle; wait for the last one.
                    wait_for_log(
                        log_path,
                        lambda t: (t.count(token) >= cycles and
                                   t.count("[Task G] stage=fresh ") >= cycles),
                        args.timeout, "final invalidation converged stage")
                else:
                    wait_for_log(log_path,
                                 lambda t: token in t, args.timeout,
                                 f"progressive stage {args.stage}")
                    if args.invalidate and args.stage != "fresh":
                        wait_for_log(
                            log_path,
                            lambda t: "[Task G] stage=fresh " in t,
                            args.timeout, "fresh-base stage")
            else:
                wait_for_log(log_path,
                             lambda t: "[OctreeRaymarchRenderer] revision " in t,
                             args.timeout, "full table revision")
            settle_end = time.monotonic() + max(0.0, args.settle_seconds)
            while time.monotonic() < settle_end:
                if args.sample_camera:
                    camera_last = sample_camera(port, camera_samples,
                                                camera_last)
                time.sleep(0.08)
            state = http_json(f"http://127.0.0.1:{port}/state", 10.0)
            camera = state.get("camera") or {}
            position = args.pos or ",".join(str(v) for v in camera.get("position", [0, 0, 0]))
            if args.target:
                target = args.target
            else:
                forward = camera.get("forward", [0, 0, -1])
                norm = max(1e-6, sum(float(v) * float(v) for v in forward) ** 0.5)
                pos_values = [float(v) for v in position.split(",")]
                target = ",".join(str(pos_values[i] + float(forward[i]) / norm * 10.0)
                                  for i in range(3))
            fov = args.fov or str(camera.get("fov", 60.0))
            query = urllib.parse.urlencode({
                "format": "png", "ui": "0", "pos": position,
                "target": target, "fov": fov})
            image = http_bytes(f"http://127.0.0.1:{port}/render?{query}")
            image_path = os.path.join(args.out_dir, f"{args.name}.png")
            with open(image_path, "wb") as handle:
                handle.write(image)
            record["capture"] = {
                "path": image_path, "bytes": len(image),
                "sha256": sha256(image), "pose": {
                    "pos": position, "target": target, "fov": fov},
            }
            record["camera_state"] = camera
            if args.sample_camera:
                record["camera_samples"] = camera_samples
    except Exception as exc:
        record["error"] = str(exc)
        status = 1
    finally:
        if process.poll() is None:
            try:
                process.send_signal(signal.SIGTERM)
                process.wait(timeout=8)
            except Exception:
                process.kill()
                try:
                    process.wait(timeout=3)
                except Exception:
                    pass
        log_handle.close()

    parsed = parse_log(log_path)
    record.update(parsed)
    if parsed["validation_lines"]:
        record["validation_errors"] = parsed["validation_lines"]
        status = 1
    with open(metadata_path, "w", encoding="utf-8") as handle:
        json.dump(record, handle, indent=2, sort_keys=True)
        handle.write("\n")
    print(json.dumps({
        "name": args.name, "status": status,
        "capture": record.get("capture", {}).get("path"),
        "stages": [s["stage"] for s in parsed["task_g_stages"]],
        "publishes": len(parsed["task_f_publishes"]),
        "validation_errors": len(parsed["validation_lines"]),
        "bench": parsed["bench"].get("frames"),
        "task_g_bench_stage": parsed["task_g_bench"].get("stage"),
    }, sort_keys=True))
    return status


if __name__ == "__main__":
    raise SystemExit(main())
