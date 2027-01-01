#!/usr/bin/env python3
"""Repeatable Vehicle Lab edit/rebuild benchmark (CPU wall p50/p95).

Starts the real engine agent server for a repository root, drives
`vehicle.scenario` over the narrow WebSocket/HTTP agent API and measures the
wall time from sending a scenario to the completion log line
(`[VehicleLab] materials updated (no restamp)` or `[VehicleLab] stamped` +
`[raymarch] published revision`). Results include per-workload p50/p95/min/max,
server-log raymarch build/publish timings when present, initial load latency,
idle `/render` latency and process RSS samples. Run under the shared GPU lock.
"""
from __future__ import annotations
import argparse, json, os, platform, re, statistics, subprocess, sys, time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import agent_client  # noqa: E402


def now_ms():
    return time.perf_counter() * 1000.0


def read_new(log_path: Path, offset: int):
    try:
        with open(log_path, "r", encoding="utf-8", errors="replace") as f:
            f.seek(offset)
            data = f.read()
            return data, f.tell()
    except FileNotFoundError:
        return "", offset


def wait_log_patterns(log_path: Path, offset: int, patterns, timeout=240.0):
    deadline = time.perf_counter() + timeout
    buf = ""
    while time.perf_counter() < deadline:
        chunk, offset = read_new(log_path, offset)
        if chunk:
            buf += chunk
            for name in patterns:
                if re.search(name, buf):
                    return name, buf, offset
        time.sleep(0.002)
    return None, buf, offset


def wait_until(pred, timeout=600.0, interval=0.05):
    deadline = time.perf_counter() + timeout
    while time.perf_counter() < deadline:
        if pred():
            return True
        time.sleep(interval)
    return False


def rss_kb(pid: int):
    try:
        for line in Path(f"/proc/{pid}/status").read_text().splitlines():
            if line.startswith("VmRSS:"):
                return int(line.split()[1])
            if line.startswith("VmHWM:"):
                pass
        txt = Path(f"/proc/{pid}/status").read_text()
        m = re.search(r"VmRSS:\s+(\d+)", txt)
        if m:
            return int(m.group(1))
        m = re.search(r"VmHWM:\s+(\d+)", txt)
        if m:
            return int(m.group(1))
    except Exception:
        pass
    return 0


def hwm_kb(pid: int):
    try:
        txt = Path(f"/proc/{pid}/status").read_text()
        m = re.search(r"VmHWM:\s+(\d+)", txt)
        if m:
            return int(m.group(1))
    except Exception:
        pass
    return 0


def pct(values, q):
    if not values:
        return None
    vals = sorted(values)
    if len(vals) == 1:
        return vals[0]
    # linear interpolation percentile
    k = (len(vals) - 1) * q
    f = int(k)
    c = min(f + 1, len(vals) - 1)
    return vals[f] + (vals[c] - vals[f]) * (k - f)


def summarize(values):
    if not values:
        return {}
    return {
        "n": len(values),
        "min_ms": round(min(values), 3),
        "p50_ms": round(pct(values, 0.5), 3),
        "p95_ms": round(pct(values, 0.95), 3),
        "max_ms": round(max(values), 3),
        "mean_ms": round(statistics.mean(values), 3),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
    ap.add_argument("--out", default="")
    ap.add_argument("--port", type=int, default=8121)
    ap.add_argument("--repeats", type=int, default=6)
    ap.add_argument("--label", default="vehicle-lab")
    ap.add_argument("--skip-creator", action="store_true")
    args = ap.parse_args()
    root = Path(args.root).resolve()
    bin_dir = root / "bin"
    out_path = Path(args.out or (root / "logs/vehicle-lab-phase13/benchmarks/bench.json"))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    server_log = out_path.with_suffix(".server.log")
    port = args.port
    url = f"http://127.0.0.1:{port}"
    env = os.environ.copy()
    env.update({
        "VULKAN_GRAPHICS_QUALITY": "maximum",
        "VULKAN_NO_AUDIO": "1",
        "VULKAN_DISABLE_PROCEDURAL_SHADING": "1",
        "VULKAN_DISPLACEMENT": "0",
        "VULKAN_SIM_PAUSED": "1",
        "VULKAN_TIME": "Afternoon",
        "VULKAN_HIDE_WINDOW": "1",
        "VULKAN_WINDOW_WIDTH": "1280",
        "VULKAN_WINDOW_HEIGHT": "720",
        "VULKAN_SERVE_PORT": str(port),
    })
    if Path("/tmp/.X11-unix/X93").exists() and Path("/tmp/opencode/t02-xauth").exists():
        env["DISPLAY"] = ":93"
        env["XAUTHORITY"] = "/tmp/opencode/t02-xauth"
        env.pop("WAYLAND_DISPLAY", None)
    log_f = open(server_log, "w", encoding="utf-8")
    t_start = now_ms()
    proc = subprocess.Popen(
        ["./app", f"--serve={port}", "--headless", "--local", "--scene", "assets/scenes/vehicle-lab.vkscene"],
        cwd=str(bin_dir), env=env, stdout=log_f, stderr=subprocess.STDOUT,
        preexec_fn=os.setsid,
    )
    client = None
    result = {
        "label": args.label,
        "root": str(root),
        "host": platform.node(),
        "platform": platform.platform(),
        "timestamp_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "repeats": args.repeats,
        "env": {k: env.get(k) for k in
                ["VULKAN_GRAPHICS_QUALITY", "VULKAN_DISABLE_PROCEDURAL_SHADING",
                 "VULKAN_DISPLACEMENT", "VULKAN_SIM_PAUSED", "VULKAN_TIME"]},
        "git_commit": subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip(),
        "build_timestamp": (bin_dir / "build_timestamp.txt").read_text().strip()
            if (bin_dir / "build_timestamp.txt").exists() else "",
        "workloads": {},
    }
    try:
        if not wait_until(lambda: proc.poll() is None and (lambda: _http_ok(url))(), 300, 0.25):
            raise RuntimeError("server did not become ready")
        client = agent_client.WebSocket(agent_client.ws_url(url))
        offset = 0
        pat, buf, offset = wait_log_patterns(
            server_log, offset,
            [r"\[VehicleLab\] stamped", r"\[raymarch\] published revision"],
            timeout=420)
        # Wait for initial stamp AND first raymarch publish.
        seen_stamp = pat is not None
        while seen_stamp:
            if re.search(r"\[raymarch\] published revision", buf):
                break
            pat2, buf2, offset = wait_log_patterns(
                server_log, offset, [r"\[raymarch\] published revision"], timeout=420)
            buf += buf2
            if not pat2:
                break
        initial_load_ms = now_ms() - t_start
        result["initial_load_ms"] = round(initial_load_ms, 3)
        result["initial_rss_kb"] = rss_kb(proc.pid)
        result["initial_hwm_kb"] = hwm_kb(proc.pid)
        log_f.flush()
        offset = server_log.stat().st_size

        def send_scenario(spec: str):
            start_size = server_log.stat().st_size
            t0 = now_ms()
            reply = client.call({"cmd": "vehicle.scenario", "scenario": spec})
            if not reply.get("ok", True):
                raise RuntimeError(f"scenario failed: {spec}: {reply}")
            # Wait for stamp or material-only log after start_size.
            pat, buf, off = wait_log_patterns(
                server_log, start_size,
                [r"\[VehicleLab\] stamped", r"\[VehicleLab\] materials updated \(no restamp\)"],
                timeout=300)
            if not pat:
                raise RuntimeError(f"no completion log for {spec}: {buf[-500:]}")
            if "stamped" in pat:
                pat2, buf2, off = wait_log_patterns(
                    server_log, off, [r"\[raymarch\] published revision"], timeout=300)
                buf += buf2
                if not pat2:
                    raise RuntimeError(f"no raymarch publish for {spec}: {buf[-500:]}")
            t1 = now_ms()
            stamp_match = re.search(r"\[VehicleLab\] stamped.*? in ([0-9.]+) ms", buf)
            build_match = re.search(r"\[raymarch\] published revision \d+: (\d+) nodes, build ([0-9.]+) ms \(([^)]+)\), publish ([0-9.]+) ms \(upload ([0-9.]+) ms\)", buf)
            return {
                "wall_ms": t1 - t0,
                "server_roundtrip_ms": None,
                "material_only": "materials updated" in pat,
                "stamp_ms": float(stamp_match.group(1)) if stamp_match else None,
                "raymarch_nodes": int(build_match.group(1)) if build_match else None,
                "raymarch_build_ms": float(build_match.group(2)) if build_match else None,
                "raymarch_mode": build_match.group(3) if build_match else None,
                "raymarch_publish_ms": float(build_match.group(4)) if build_match else None,
                "raymarch_upload_ms": float(build_match.group(5)) if build_match else None,
            }

        def measure_series(name, scenario_fn, repeats):
            samples = []
            for i in range(repeats):
                spec = scenario_fn(i)
                r = send_scenario(spec)
                r["scenario"] = spec
                samples.append(r)
                log_f.flush()
            peaks = [hwm_kb(proc.pid) or rss_kb(proc.pid)]
            result["workloads"][name] = {
                "samples": samples,
                "wall": summarize([s["wall_ms"] for s in samples]),
                "stamp_ms": summarize([s["stamp_ms"] for s in samples if s["stamp_ms"] is not None]),
                "raymarch_build_ms": summarize([s["raymarch_build_ms"] for s in samples if s["raymarch_build_ms"] is not None]),
                "raymarch_publish_ms": summarize([s["raymarch_publish_ms"] for s in samples if s["raymarch_publish_ms"] is not None]),
                "material_only_count": sum(1 for s in samples if s["material_only"]),
                "hwm_kb": peaks[0],
                "rss_kb": rss_kb(proc.pid),
            }

        # Baseline/common workloads (valid on old and new binaries).
        send_scenario("reset;vehicle=vehicle.sedan.standard")
        measure_series("paint_change",
                       lambda i: f"paint={120 + 30 * (i % 4)},0.55,0.40", args.repeats)
        send_scenario("reset;vehicle=vehicle.sedan.standard;steer=0")
        measure_series("dimension_change",
                       lambda i: f"steer={25 if i % 2 == 0 else 0}", args.repeats)
        send_scenario("reset;vehicle=vehicle.sedan.standard")
        parts = ["wheel.sport18", "wheel.alloy16"]
        measure_series("part_install",
                       lambda i: f"part={parts[i % len(parts)]}", args.repeats)
        # Creator parametric edit when supported (new build); skipped cleanly if
        # the server rejects the scenario command.
        if not args.skip_creator:
            try:
                send_scenario("reset;creator=vehicle.sedan.standard")
                measure_series("creator_dimension",
                               lambda i: f"creatorparam=wheelbase:{2.90 + 0.10 * (i % 3):.2f}", args.repeats)
            except Exception as exc:
                result["workloads"]["creator_dimension"] = {"unavailable": str(exc)}

        # Idle showroom frame/render latency (5 PNG renders, UI off).
        import urllib.request
        render_times = []
        for _ in range(5):
            t0 = time.perf_counter()
            try:
                with urllib.request.urlopen(f"{url}/render?format=png&width=1280&height=720&ui=0", timeout=180) as resp:
                    resp.read()
                render_times.append((time.perf_counter() - t0) * 1000.0)
            except Exception as exc:
                result.setdefault("render_error", str(exc))
                break
        result["idle_render_ms"] = summarize(render_times)
        result["final_rss_kb"] = rss_kb(proc.pid)
        result["final_hwm_kb"] = hwm_kb(proc.pid)
        if proc.poll() is None:
            os.killpg(os.getpgid(proc.pid), 15)
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(os.getpgid(proc.pid), 9)
        if client:
            try:
                client.sock.close()
            except Exception:
                pass
        result["returncode"] = proc.returncode
    except Exception as exc:
        result["error"] = str(exc)
        try:
            if proc.poll() is None:
                os.killpg(os.getpgid(proc.pid), 9)
        except Exception:
            pass
    finally:
        log_f.close()
    out_path.write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps({k: v for k, v in result.items() if k != "workloads"}, indent=2))
    for name, data in result.get("workloads", {}).items():
        if "wall" in data:
            print(f"{name}: wall p50={data['wall']['p50_ms']:.1f} p95={data['wall']['p95_ms']:.1f} "
                  f"stamp p50={data.get('stamp_ms', {}).get('p50_ms')} "
                  f"publish p50={data.get('raymarch_publish_ms', {}).get('p50_ms')} "
                  f"material_only={data['material_only_count']}")
        else:
            print(f"{name}: {data}")
    return 0 if "error" not in result else 1


def _http_ok(url):
    import urllib.request
    try:
        with urllib.request.urlopen(url + "/state", timeout=2) as r:
            return r.status == 200
    except Exception:
        return False


if __name__ == "__main__":
    sys.exit(main())
