#!/usr/bin/env python3
"""Probe the live (non-flat) procedural shading path on the Football Stadium.

Launches no server itself; run_stadium_live_procedural_probe.sh starts the
headless Maximum app without VULKAN_DISABLE_PROCEDURAL_SHADING and passes the
server PID here. The probe waits for contentReady, requests one render, and
records whether the RADV cold-compile/device path survives. Evidence stays
under logs/stadium-material-correction/live/.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
import capture_football_stadium_views as base


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--url", default="http://127.0.0.1:8102")
    parser.add_argument("--out", required=True)
    parser.add_argument("--wait", type=float, default=1800.0)
    parser.add_argument("--timeout", type=float, default=300.0)
    parser.add_argument("--server-pid", type=int, default=None)
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    base_url = args.url.rstrip("/")
    record = {
        "mode": "live-procedural",
        "url": base_url,
        "server_pid": args.server_pid,
        "flat_disabled": False,
        "scene_ready": False,
        "render_requested": False,
        "render_ok": False,
        "error": "",
    }
    try:
        state = base.wait_ready(base_url, args.wait, args.server_pid)
        record["scene_ready"] = True
        record["scene"] = state.get("scene", {})
        record["render"] = state.get("render", {})
        time.sleep(5.0)
        record["render_requested"] = True
        png = os.path.join(args.out, "live_probe.png")
        info = base.render(base_url, png, (0, 11, 104), (0, 4, 74), 58,
                           args.timeout)
        record["render_ok"] = True
        record["render_info"] = info
        print(f"live procedural probe render OK: {info}", flush=True)
    except BaseException as exc:  # noqa: BLE001 - record exact blocker
        record["error"] = f"{type(exc).__name__}: {exc}"
        print(f"live procedural probe failed: {record['error']}", flush=True)
    with open(os.path.join(args.out, "probe.json"), "w", encoding="utf-8") as fh:
        json.dump(record, fh, indent=2)
        fh.write("\n")
    return 0 if record["render_ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
