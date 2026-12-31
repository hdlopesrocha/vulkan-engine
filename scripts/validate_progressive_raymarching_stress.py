#!/usr/bin/env python3
"""Task H production GPU lifecycle/camera/scene-switch stress driver.

Runs the real headless Maximum-quality app with the opt-in Task F/G progressive
path, drives camera motion through the agent WebSocket API, transitions scenes
through `scene.load`, or publishes chunked revisions, and records raw app logs
plus structured JSON evidence. Every app run uses an isolated runtime snapshot
and must be launched under the shared GPU build lock.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import agent_client  # noqa: E402
from validate_progressive_raymarching_gpu import (  # noqa: E402
    BIN, free_port, http_json, parse_log, read_log,
)

SLOT_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] Task G frame slot=(\d+) revision=(\d+) "
    r"publicationSeq=(\d+) sourceEpoch=(\d+) nodes=(\d+) roots=(\d+) "
    r"tableRev=(\d+):(\d+)(?: bindMs=([0-9.]+))?")
PUBLISH_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] Task F progressive GPU published "
    r"version=(\d+):(\d+) publicationSeq=(\d+) sourceEpoch=(\d+) "
    r"nodes=(\d+) roots=(\d+) plan=(\w+) changedBytes=(\d+) "
    r"avoidedBytes=(\d+) ops=(\d+) retired=(\d+)"
    r"(?: publishMs=([0-9.]+))?(?: tableHash=([0-9a-f]+))?")
RELEASE_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] revision (\d+) released"
    r"(?: publicationSeq=(\d+) sourceEpoch=(\d+) nodes=(\d+))?")
STAGE_RE = re.compile(r"\[Task G\] stage=(\S+) step=(\d+) total=(\d+) nodes=(\d+)")
FRAME_TRACE_RE = re.compile(
    r"\[Task H Frame\] frame=(\d+) gpu=([0-9.eE+-]+) "
    r"traversal=([0-9.eE+-]+) solid_shade=([0-9.eE+-]+) "
    r"water_shade=([0-9.eE+-]+) water=([0-9.eE+-]+) "
    r"post=([0-9.eE+-]+) sky=([0-9.eE+-]+) "
    r"cpu_update=([0-9.eE+-]+) cpu_record=([0-9.eE+-]+)")
FULL_REV_LINE_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] revision (\d+) shared: (\d+) nodes, "
    r"(\d+) roots,.*?upload=([a-z-]+) ([0-9.]+) ms")
VALIDATION_LINES = (
    "Validation Error", "VUID-", "VK_ERROR_DEVICE_LOST", "DEVICE_LOST",
    "Device lost", "device lost",
)


def ordered_lifecycle_events(text: str) -> list[dict]:
    events = []
    for line_no, line in enumerate(text.splitlines(), 1):
        m = PUBLISH_RE.search(line)
        if m:
            events.append({
                "kind": "publish", "line": line_no,
                "version": f"{m.group(1)}:{m.group(2)}",
                "publication_sequence": int(m.group(3)),
                "source_epoch": int(m.group(4)), "nodes": int(m.group(5)),
                "roots": int(m.group(6)), "plan": m.group(7),
                "changed_bytes": int(m.group(8)),
                "avoided_bytes": int(m.group(9)), "ops": int(m.group(10)),
                "retired": int(m.group(11)),
                "publish_ms": float(m.group(12))
                if m.group(12) is not None else None,
                "table_hash": m.group(13) if m.group(13) is not None else None,
            })
            continue
        m = SLOT_RE.search(line)
        if m:
            events.append({
                "kind": "bind", "line": line_no, "slot": int(m.group(1)),
                "revision": int(m.group(2)),
                "publication_sequence": int(m.group(3)),
                "source_epoch": int(m.group(4)), "nodes": int(m.group(5)),
                "roots": int(m.group(6)),
                "table_revision": f"{m.group(7)}:{m.group(8)}",
                "bind_ms": float(m.group(9))
                if m.group(9) is not None else None,
            })
            continue
        m = RELEASE_RE.search(line)
        if m:
            events.append({
                "kind": "release", "line": line_no,
                "revision": int(m.group(1)),
                "publication_sequence": int(m.group(2))
                if m.group(2) is not None else None,
                "source_epoch": int(m.group(3))
                if m.group(3) is not None else None,
                "nodes": int(m.group(4))
                if m.group(4) is not None else None,
            })
    return events


def percentile(values: list[float], p: float) -> float:
    if not values:
        return 0.0
    ordered = sorted(values)
    index = min(len(ordered) - 1,
                max(0, int(round((len(ordered) - 1) * p / 100.0))))
    return ordered[index]


def frame_trace_summary(text: str) -> dict:
    rows = []
    for m in FRAME_TRACE_RE.finditer(text):
        rows.append({
            "frame": int(m.group(1)), "gpu_ms": float(m.group(2)),
            "traversal_ms": float(m.group(3)),
            "solid_shade_ms": float(m.group(4)),
            "water_shade_ms": float(m.group(5)),
            "water_ms": float(m.group(6)),
            "post_ms": float(m.group(7)), "sky_ms": float(m.group(8)),
            "cpu_update_ms": float(m.group(9)),
            "cpu_record_ms": float(m.group(10)),
        })
    summary = {"frames": len(rows), "rows": rows}
    for key in ("gpu_ms", "traversal_ms", "solid_shade_ms",
                "water_shade_ms", "water_ms", "post_ms", "sky_ms",
                "cpu_update_ms", "cpu_record_ms"):
        values = [row[key] for row in rows]
        summary[key] = {
            "mean": round(sum(values) / len(values), 4) if values else 0.0,
            "median": round(percentile(values, 50.0), 4),
            "p95": round(percentile(values, 95.0), 4),
            "max": round(max(values), 4) if values else 0.0,
        }
    return summary


def analyse_slots(events: list[dict]) -> dict:
    bound = {}
    published = []
    released = []
    was_bound = set()
    violations = []
    overlap_observed = False
    latest_pub = None
    last_publish_seq = None
    lineage = 1

    def reset_lineage():
        nonlocal bound, was_bound, released, published
        nonlocal latest_pub, last_publish_seq, overlap_observed, lineage
        lineage += 1
        bound = {}
        was_bound = set()
        released = []
        published = []
        latest_pub = None
        last_publish_seq = None
        overlap_observed = False

    for event in events:
        if event["kind"] == "publish":
            seq = event["publication_sequence"]
            if last_publish_seq is not None and seq <= last_publish_seq:
                reset_lineage()
            if latest_pub is not None and any(
                    v != seq for v in bound.values()):
                overlap_observed = True
            last_publish_seq = seq
            latest_pub = seq
            published.append(seq)
        elif event["kind"] == "bind":
            seq = event["publication_sequence"]
            if seq in released:
                if not bound:
                    # uploadProgressive() binds the new revision before logging
                    # its publish line. After a coordinator/scene reset the new
                    # lineage reuses sequence 1, so an unbound slot beginning
                    # that lineage is valid; an active slot reusing a released
                    # sequence is not.
                    reset_lineage()
                else:
                    violations.append(
                        f"slot {event['slot']} bound to already-released "
                        f"publication {seq}")
            was_bound.add(seq)
            bound[event["slot"]] = seq
        elif event["kind"] == "release":
            seq = event["publication_sequence"]
            if seq is None:
                continue
            if seq not in was_bound:
                violations.append(
                    f"released publication {seq} was never bound to a slot")
            if seq not in released:
                released.append(seq)
            # A release fires when the last descriptor reference ends, so no
            # slot remains bound to that sequence; remove all stale mappings.
            bound = {slot: value for slot, value in bound.items()
                     if value != seq}
    return {
        "events": events,
        "lineages": lineage,
        "published_publication_sequences": published,
        "latest_publication_sequence": latest_pub,
        "latest_bound_by_slot": {str(k): v for k, v in sorted(bound.items())},
        "released_publication_sequences": released,
        "latest_publication_released":
            latest_pub is not None and latest_pub in released,
        "all_slots_on_latest":
            latest_pub is not None and bool(bound) and
            all(v == latest_pub for v in bound.values()),
        "overlap_old_and_new_slot_revisions_observed": overlap_observed,
        "violations": violations,
    }

def start_app(args, extra_env: dict, name: str):
    os.makedirs(args.out_dir, exist_ok=True)
    port = free_port()
    log_path = os.path.join(args.out_dir, f"{name}.log")
    runtime_dir = os.path.abspath(args.runtime_dir)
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
    env.update(extra_env)
    env["VULKAN_TASK_H_FRAME_TRACE"] = "1"
    cmd = [
        os.path.join(runtime_dir, "app"), f"--serve={port}", "--headless",
        "--local", "--scene", os.path.join("assets", "scenes", args.scene),
    ]
    handle = open(log_path, "wb")
    process = subprocess.Popen(cmd, cwd=runtime_dir, env=env,
                               stdout=handle, stderr=subprocess.STDOUT)
    return process, port, log_path, handle, env, cmd


def wait_log(path: str, predicate, timeout: float, what: str, process=None):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process is not None and process.poll() is not None:
            raise RuntimeError(f"app exited early with {process.returncode} while waiting for {what}")
        text = read_log(path)
        if predicate(text):
            return text
        time.sleep(0.1)
    raise RuntimeError(f"timeout waiting for {what} in {path}")


def wait_content_ready(port: int, timeout: float, process, path=None):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"app exited early with {process.returncode}")
        try:
            state = http_json(f"http://127.0.0.1:{port}/state", 2.0)
        except Exception:
            state = None
        if state and (state.get("scene") or {}).get("contentReady", False):
            return state
        time.sleep(0.1)
    raise RuntimeError("timeout waiting for contentReady")


def stop_app(process, handle):
    if process.poll() is None:
        process.send_signal(signal.SIGTERM)
        try:
            process.wait(timeout=10)
        except Exception:
            process.kill()
            try:
                process.wait(timeout=3)
            except Exception:
                pass
    handle.close()


def write_record(path: str, record: dict):
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(record, handle, indent=2, sort_keys=True)
        handle.write("\n")


def scenario_frame_slots(args):
    extra = {
        "VULKAN_PROGRESSIVE_GPU_STREAMING": "1",
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST": "1",
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE": "converged",
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_PUBLISH_CHUNK":
            str(args.publish_chunk),
    }
    process, port, log_path, handle, env, cmd = start_app(
        args, extra, args.name)
    record = {"scenario": "frame-slots", "scene": args.scene,
              "log": log_path, "command": cmd, "publish_chunk":
              args.publish_chunk, "environment": extra}
    try:
        wait_content_ready(port, args.timeout, process)
        wait_log(log_path, lambda t: "[Task G] stage=converged " in t,
                 args.timeout, "converged stage", process)
        time.sleep(max(0.0, args.settle_seconds))
        state = http_json(f"http://127.0.0.1:{port}/state", 5.0)
        record["final_scene_state"] = state.get("scene")
    except Exception as exc:
        record["error"] = str(exc)
    finally:
        stop_app(process, handle)
    text = read_log(log_path)
    parsed = parse_log(log_path)
    events = ordered_lifecycle_events(text)
    record.update(parsed)
    record["lifecycle"] = analyse_slots(events)
    record["frame_trace"] = frame_trace_summary(text)
    record["validation_lines"] = parsed.get("validation_lines", [])
    record["success"] = (
        "error" not in record and
        not record["validation_lines"] and
        not record["lifecycle"]["violations"] and
        record["lifecycle"]["overlap_old_and_new_slot_revisions_observed"] and
        record["lifecycle"]["all_slots_on_latest"] and
        not record["lifecycle"]["latest_publication_released"])
    write_record(os.path.join(args.out_dir, f"{args.name}.json"), record)
    return 0 if record["success"] else 1


def scenario_camera(args):
    extra = {
        "VULKAN_PROGRESSIVE_GPU_STREAMING": "1",
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST": "1",
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE": "converged",
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_MAX_STEPS":
            str(args.max_steps),
        "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_PUBLISH_CHUNK":
            str(args.publish_chunk),
    }
    process, port, log_path, handle, env, cmd = start_app(
        args, extra, args.name)
    record = {"scenario": "camera-motion", "scene": args.scene,
              "log": log_path, "command": cmd, "environment": extra,
              "motion": [], "responses": []}
    ws = None
    try:
        initial = wait_content_ready(port, args.timeout, process)
        record["initial_scene_state"] = initial.get("scene")
        cam = initial.get("camera") or {}
        base_pos = [float(v) for v in cam.get("position", [0, 0, 0])]
        base_forward = [float(v) for v in cam.get("forward", [0, 0, -1])]
        target = [base_pos[i] + base_forward[i] * 100.0 for i in range(3)]
        ws = agent_client.WebSocket(f"ws://127.0.0.1:{port}/ws")
        wait_log(log_path,
                 lambda t: "[OctreeRaymarchRenderer] Task F progressive GPU published" in t,
                 args.timeout, "initial progressive publication", process)
        deadline = time.monotonic() + args.duration
        step = 0
        while time.monotonic() < deadline:
            phase = step * 0.17
            import math
            pos = [
                base_pos[0] + 45.0 * (1.0 + 0.6 * (step % 3 - 1)) * math.cos(phase),
                base_pos[1] + 12.0 * math.sin(phase * 1.7),
                base_pos[2] + 45.0 * (1.0 + 0.6 * (step % 4 - 1)) * math.sin(phase),
            ]
            tgt = [
                target[0] + 25.0 * math.sin(phase * 0.8),
                target[1] + 10.0 * math.cos(phase * 1.3),
                target[2] + 25.0 * math.cos(phase * 0.6),
            ]
            command = {"cmd": "camera.set", "position": pos, "target": tgt}
            response = ws.call(command)
            record["responses"].append({
                "step": step, "response": response,
                "at": round(time.monotonic(), 4),
            })
            record["motion"].append({
                "step": step, "position": pos, "target": tgt,
            })
            if step % 4 == 0:
                try:
                    state = http_json(f"http://127.0.0.1:{port}/state", 1.5)
                    record.setdefault("sampled_camera", []).append({
                        "step": step, "camera": state.get("camera"),
                        "scene": state.get("scene"),
                    })
                except Exception as exc:
                    record.setdefault("state_errors", []).append(str(exc))
            step += 1
            time.sleep(0.08)
        wait_log(log_path, lambda t: "[Task G] stage=converged " in t,
                 args.timeout, "converged stage", process)
        time.sleep(max(0.0, args.settle_seconds))
        state = http_json(f"http://127.0.0.1:{port}/state", 5.0)
        record["final_camera"] = state.get("camera")
        record["final_scene_state"] = state.get("scene")
        try:
            import urllib.parse
            import urllib.request
            cam = state.get("camera") or {}
            pos = ",".join(str(v) for v in cam.get("position", [0, 0, 0]))
            fwd = cam.get("forward", [0, 0, -1])
            target_s = ",".join(
                str(float(cam.get("position", [0, 0, 0])[i]) + float(fwd[i]) * 10.0)
                for i in range(3))
            q = urllib.parse.urlencode({
                "format": "png", "ui": "0", "pos": pos,
                "target": target_s, "fov": str(cam.get("fov", 60.0))})
            with urllib.request.urlopen(
                    f"http://127.0.0.1:{port}/render?{q}", timeout=120.0) as r:
                image = r.read()
            image_path = os.path.join(args.out_dir, f"{args.name}.png")
            with open(image_path, "wb") as f:
                f.write(image)
            record["capture"] = {"path": image_path, "bytes": len(image)}
        except Exception as exc:
            record.setdefault("capture_errors", []).append(str(exc))
    except Exception as exc:
        record["error"] = str(exc)
    finally:
        if ws is not None:
            try:
                ws.sock.close()
            except Exception:
                pass
        stop_app(process, handle)
    text = read_log(log_path)
    parsed = parse_log(log_path)
    events = ordered_lifecycle_events(text)
    record.update(parsed)
    record["lifecycle"] = analyse_slots(events)
    record["frame_trace"] = frame_trace_summary(text)
    record["validation_lines"] = parsed.get("validation_lines", [])
    record["success"] = (
        "error" not in record and
        not record["validation_lines"] and
        not record["lifecycle"]["violations"] and
        len(record["motion"]) >= 8 and
        len(record.get("sampled_camera", [])) >= 1 and
        any(s["stage"] == "converged"
            for s in record.get("task_g_stages", [])))
    write_record(os.path.join(args.out_dir, f"{args.name}.json"), record)
    return 0 if record["success"] else 1


def scenario_scene_switch(args):
    extra = {}
    if args.progressive:
        extra.update({
            "VULKAN_PROGRESSIVE_GPU_STREAMING": "1",
            "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST": "1",
            "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE": "initial",
            "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_MAX_STEPS": "40",
        })
    elif args.progressive_without_provider:
        extra["VULKAN_PROGRESSIVE_GPU_STREAMING"] = "1"
    process, port, log_path, handle, env, cmd = start_app(
        args, extra, args.name)
    record = {"scenario": "scene-switch", "progressive": args.progressive,
              "progressive_without_provider": args.progressive_without_provider,
              "scene": args.scene, "log": log_path, "command": cmd,
              "environment": extra, "transitions": []}
    try:
        wait_content_ready(port, args.timeout, process)
        if args.progressive:
            wait_log(log_path,
                     lambda t: "[Task G] stage=initial " in t,
                     args.timeout, "initial progressive stage", process)
        else:
            wait_log(log_path,
                     lambda t: "[OctreeRaymarchRenderer] revision " in t,
                     args.timeout, "initial full-table revision", process)
        initial_text = read_log(log_path)
        events_before = len(ordered_lifecycle_events(initial_text))
        full_before = len(FULL_REV_LINE_RE.findall(initial_text))
        ws = agent_client.WebSocket(f"ws://127.0.0.1:{port}/ws")
        try:
            paths = [
                "assets/scenes/water-environments.vkscene",
                "assets/scenes/volumetric-sunlight.vkscene",
                "assets/scenes/empty.vkscene",
                "assets/scenes/test.vkscene",
            ]
            for path in paths:
                response = ws.call({"cmd": "scene.load", "path": path})
                target_name = os.path.basename(path)
                deadline = time.monotonic() + args.timeout
                ready = False
                while time.monotonic() < deadline:
                    if process.poll() is not None:
                        raise RuntimeError(
                            f"app exited with {process.returncode} loading {target_name}")
                    try:
                        state = http_json(f"http://127.0.0.1:{port}/state", 2.0)
                    except Exception:
                        state = None
                    scene = (state or {}).get("scene") or {}
                    if (scene.get("contentReady") and
                            os.path.basename(str(scene.get("path", ""))) ==
                            target_name and
                            not scene.get("contentLoading", False)):
                        ready = True
                        break
                    time.sleep(0.1)
                if not ready:
                    raise RuntimeError(f"timeout loading {target_name}")
                is_empty = path.endswith("empty.vkscene")
                wait_deadline = time.monotonic() + (
                    5.0 if is_empty else args.timeout)
                while time.monotonic() < wait_deadline:
                    text_now = read_log(log_path)
                    if is_empty:
                        if any(e["kind"] == "release"
                               for e in ordered_lifecycle_events(text_now)[events_before:]):
                            break
                    elif args.progressive:
                        if any(e["kind"] == "publish"
                               for e in ordered_lifecycle_events(text_now)[events_before:]):
                            break
                    elif len(FULL_REV_LINE_RE.findall(text_now)) > full_before:
                        break
                    if process.poll() is not None:
                        raise RuntimeError(
                            f"app exited with {process.returncode} after {target_name}")
                    time.sleep(0.1)
                time.sleep(0.25)
                text_now = read_log(log_path)
                events_after = ordered_lifecycle_events(text_now)
                new_events = events_after[events_before:]
                events_before = len(events_after)
                all_full = list(FULL_REV_LINE_RE.finditer(text_now))
                new_full = all_full[full_before:]
                full_before = len(all_full)
                full_revisions = [
                    {"version": int(m.group(1)), "nodes": int(m.group(2)),
                     "roots": int(m.group(3)), "upload": m.group(4),
                     "upload_ms": float(m.group(5))}
                    for m in new_full
                ]
                record["transitions"].append({
                    "path": path, "response": response,
                    "scene_state": state.get("scene"),
                    "events": new_events,
                    "full_revisions": full_revisions,
                })
            ws.sock.close()
        finally:
            pass
        time.sleep(max(0.0, args.settle_seconds))
    except Exception as exc:
        record["error"] = str(exc)
    finally:
        stop_app(process, handle)
    text = read_log(log_path)
    parsed = parse_log(log_path)
    events = ordered_lifecycle_events(text)
    record.update(parsed)
    record["lifecycle"] = analyse_slots(events)
    record["frame_trace"] = frame_trace_summary(text)
    record["validation_lines"] = parsed.get("validation_lines", [])
    record["no_eligible_layer_logged"] = "[Task G] no eligible progressive layer" in text
    record["task_g_driver_inits"] = text.count(
        "[Task G] validation driver initialized")
    # The scene-switch scenario checks all loads completed ready without
    # validation errors and that empty scene cleared/released progressive
    # resources or full-table path uploaded a fresh revision.
    released_after_empty = any(
        t["path"].endswith("empty.vkscene") and
        any(e["kind"] == "release" for e in t["events"])
        for t in record["transitions"])
    progressive_publish_nonempty = args.progressive and all(
        any(e["kind"] == "publish" for e in t["events"])
        for t in record["transitions"]
        if not t["path"].endswith("empty.vkscene"))
    full_revision_nonempty = all(
        bool(t.get("full_revisions"))
        for t in record["transitions"]
        if not t["path"].endswith("empty.vkscene"))
    no_progressive_publish = not parsed.get("task_f_publishes")
    record["progressive_enabled_logged"] = (
        "[OctreeRaymarchRenderer] VULKAN_PROGRESSIVE_GPU_STREAMING=1: "
        "Task F progressive GPU streaming enabled" in text)
    flag_ok = (not args.progressive_without_provider or
               record["progressive_enabled_logged"])
    record["success"] = (
        "error" not in record and len(record["transitions"]) == 4 and
        not record["validation_lines"] and
        ((args.progressive and released_after_empty and
          progressive_publish_nonempty) or
         (not args.progressive and full_revision_nonempty and
          no_progressive_publish and flag_ok)))
    write_record(os.path.join(args.out_dir, f"{args.name}.json"), record)
    return 0 if record["success"] else 1


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--scenario", choices=[
        "frame-slots", "camera", "scene-switch", "scene-switch-full"],
        required=True)
    parser.add_argument("--scene", default="test.vkscene")
    parser.add_argument("--runtime-dir",
                        default=os.environ.get("TASK_H_RUNTIME_DIR", BIN))
    parser.add_argument("--out-dir", default=os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "logs", "camera-prioritized-morton", "task-h", "stress"))
    parser.add_argument("--name", required=True)
    parser.add_argument("--publish-chunk", type=int, default=4)
    parser.add_argument("--max-steps", type=int, default=300)
    parser.add_argument("--duration", type=float, default=8.0)
    parser.add_argument("--settle-seconds", type=float, default=1.5)
    parser.add_argument("--timeout", type=float, default=300.0)
    parser.add_argument("--progressive", action="store_true")
    parser.add_argument("--progressive-without-provider", action="store_true",
                        help="enable VULKAN_PROGRESSIVE_GPU_STREAMING opt-in "
                             "without the Task G validation driver/provider so "
                             "full-table fallback must remain active")
    args = parser.parse_args()
    if args.scenario == "frame-slots":
        return scenario_frame_slots(args)
    if args.scenario == "camera":
        return scenario_camera(args)
    if args.scenario == "scene-switch":
        args.progressive = True
        return scenario_scene_switch(args)
    args.progressive = False
    args.scene = args.scene if args.scene != "test.vkscene" else "lighting-test.vkscene"
    return scenario_scene_switch(args)


if __name__ == "__main__":
    raise SystemExit(main())
