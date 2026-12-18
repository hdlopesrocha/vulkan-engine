#!/usr/bin/env python3
"""Exercise the T8 64 KiB page-diff publish on a second table revision.

The renderer publishes a full upload for the first revision, then uploads only
the changed 64 KiB node pages (device-copying the rest from the previous
revision) for later revisions. That second path needs a scene edit to run at
all, so this script drives the agent API: apply one bounded brush edit to one
layer, wait for the next `[OctreeRaymarchRenderer] revision ... shared:` line,
and record the publish path, the uploaded byte counts and a camera-fixed frame.

It works headlessly and never starts or stops the engine. Run it against the
agent server (`make serve`) and repeat with `VULKAN_OCTREE_PARTIAL_UPLOAD=0`
(the full-upload control):

    # terminal 1 (partial path, the default)
    VULKAN_OCTREE_PUBLISH_HASH=1 make serve

    # terminal 2
    scripts/verify_octree_partial_publish.py run

    # close the app, then the control run
    VULKAN_OCTREE_PUBLISH_HASH=1 VULKAN_OCTREE_PARTIAL_UPLOAD=0 make serve
    scripts/verify_octree_partial_publish.py run

    # after both runs
    scripts/verify_octree_partial_publish.py compare

`run` detects which mode produced the log (the renderer prints
`VULKAN_OCTREE_PARTIAL_UPLOAD=0: full table uploads` at init) and writes its
artifacts to logs/octree_partial_publish/<mode>/. `compare` requires one
partial and one full run, then checks:

  * the second revision's table hash (VULKAN_OCTREE_PUBLISH_HASH=1) matches,
  * its node and root counts match,
  * the partial run reports `upload=partial` (an `upload=full`/`adopt` second
    publish means the edit shifted node indices or changed nothing, so the
    page-diff path was not exercised),
  * the post-edit frames stay within --max-mean-diff (png_diff statistics; the
    engine's sky/water/wind animation differs between two runs, so the frame is
    a smoke check and the hash is the strict gate).

Exit status: 0 on success, 1 on a failed check, 2 on a usage/IO problem.

This is a developer verification tool: it edits the scene through the same
unauthenticated API documented in docs/specs/agent-api.md.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(SCRIPT_DIR)
sys.path.insert(0, SCRIPT_DIR)

try:
    import agent_client
except ImportError as error:  # pragma: no cover - always present in-tree
    raise SystemExit(f"cannot import scripts/agent_client.py: {error}")

REVISION_RE = re.compile(
    r"\[OctreeRaymarchRenderer\] revision (\d+) shared: (\d+) nodes, (\d+) roots,"
    r"(.*?)upload=([a-z-]+) ([0-9.]+) ms(.*)$"
)
HASH_RE = re.compile(r"hash=([0-9a-f]{16})")
PATH_RE = re.compile(r"VULKAN_OCTREE_PARTIAL_UPLOAD=0")
DIFF_RE = re.compile(
    r"mean=([0-9.]+).*?differing=([0-9.]+).*?max=([0-9.]+)"
)


def die(message: str, code: int = 2) -> "NoReturn":
    print(f"error: {message}", file=sys.stderr)
    raise SystemExit(code)


def parse_vec(text: str | None):
    if text is None:
        return None
    values = [float(v) for v in text.replace(" ", "").split(",") if v != ""]
    if len(values) != 3:
        die(f"expected three comma-separated numbers, got '{text}'")
    return values


def fmt_vec(values) -> str:
    return ",".join(f"{v:g}" for v in values)


def http_json(url: str, timeout: float = 30.0):
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return json.load(response)


def http_bytes(url: str, timeout: float = 120.0) -> bytes:
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return response.read()


def ws_command(url: str, command: dict) -> dict:
    websocket = agent_client.WebSocket(agent_client.ws_url(url))
    try:
        return websocket.call(command)
    finally:
        websocket.sock.close()


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def png_diff(path_a: str, path_b: str) -> dict | None:
    """Run the dependency-free scripts/png_diff.py and parse its one line."""
    tool = os.path.join(SCRIPT_DIR, "png_diff.py")
    if not os.path.isfile(tool):
        return None
    result = subprocess.run(
        [sys.executable, tool, path_a, path_b],
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode != 0:
        return None
    match = DIFF_RE.search(result.stdout)
    if not match:
        return None
    return {
        "mean": float(match.group(1)),
        "differing_pct": float(match.group(2)),
        "max": float(match.group(3)),
    }


def log_mode(path: str) -> str:
    """partial unless the run's init printed the full-upload escape hatch."""
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        text = handle.read()
    return "full" if PATH_RE.search(text) else "partial"


def read_publishes(path: str, start: int = 0) -> list[dict]:
    """Parse every publish line at or after byte offset `start`."""
    try:
        with open(path, "rb") as handle:
            handle.seek(start)
            text = handle.read().decode("utf-8", "replace")
    except OSError as error:
        die(f"cannot read the app log {path}: {error}")
    publishes = []
    for line in text.splitlines():
        match = REVISION_RE.search(line)
        if not match:
            # Keep raw hash-only lines out; a publish line always matches.
            continue
        tail = match.group(7)
        hash_match = HASH_RE.search(tail)
        publishes.append(
            {
                "version": int(match.group(1)),
                "nodes": int(match.group(2)),
                "roots": int(match.group(3)),
                "path": match.group(5),
                "ms": float(match.group(6)),
                "hash": hash_match.group(1) if hash_match else None,
                "line": line.strip(),
            }
        )
    return publishes


def log_size(path: str) -> int:
    try:
        return os.path.getsize(path)
    except OSError as error:
        die(f"cannot stat the app log {path}: {error}")


def wait_for(predicate, timeout: float, interval: float, what: str):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = predicate()
        if value:
            return value
        time.sleep(interval)
    die(f"timed out after {timeout:.0f}s waiting for {what}", 1)


def capture(url: str, path: str, pose: dict) -> dict:
    query = {"format": "png", "ui": "0"}
    query.update(pose)
    full = f"{agent_client.base_url(url)}/render?{urllib.parse.urlencode(query)}"
    data = http_bytes(full)
    with open(path, "wb") as handle:
        handle.write(data)
    return {"path": path, "bytes": len(data), "sha256": sha256_bytes(data)}


def write_json(path: str, payload: dict) -> None:
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, sort_keys=True)
        handle.write("\n")


def cmd_run(args) -> int:
    try:
        health = http_json(f"{agent_client.base_url(args.url)}/health", 10)
    except (urllib.error.URLError, OSError) as error:
        die(
            f"cannot reach the agent server at {args.url} ({error}); "
            "start it with `make serve` and retry"
        )

    if not os.path.isfile(args.log):
        die(f"missing app log {args.log}; run the app through `make serve` (it tees to logs/run.log)")
    mode = log_mode(args.log)
    label = args.label or mode
    out_dir = os.path.join(args.out_root, label)
    os.makedirs(out_dir, exist_ok=True)
    if args.expect and args.expect != "any" and args.expect != mode:
        die(
            f"the log says this is the {mode} run, but --expect {args.expect} was given; "
            "restart the app with the requested VULKAN_OCTREE_PARTIAL_UPLOAD setting",
            1,
        )

    # Wait for the scene and the first raymarch revision. /render blocks until a
    # frame is available, so one successful capture is the readiness probe.
    def ready():
        try:
            state = http_json(f"{agent_client.base_url(args.url)}/state", 30)
        except (urllib.error.URLError, OSError, ValueError):
            return None
        if not (state.get("scene") or {}).get("contentReady", False):
            return None
        return state

    state = wait_for(ready, args.timeout, 1.0, "scene contentReady")
    wait_for(
        lambda: read_publishes(args.log)[-1:] or None,
        args.timeout,
        1.0,
        "the first raymarch revision publish (is the scene raymarchable?)",
    )
    base_publish = read_publishes(args.log)[-1]

    camera = state.get("camera") or {}
    position = parse_vec(args.pos) if args.pos else camera.get("position")
    if not position:
        die("no camera position in /state; pass --pos x,y,z")
    if args.target:
        target = parse_vec(args.target)
    else:
        forward = camera.get("forward") or [0.0, 0.0, -1.0]
        target = [position[i] + forward[i] * args.distance for i in range(3)]
    fov = args.fov if args.fov is not None else float(camera.get("fov", 60.0))
    pose = {"pos": fmt_vec(position), "target": fmt_vec(target), "fov": f"{fov:g}"}
    pose_key = {
        "pos": [round(v, 3) for v in position],
        "target": [round(v, 3) for v in target],
        "fov": round(fov, 3),
    }

    before = capture(args.url, os.path.join(out_dir, "before.png"), pose)

    centre = parse_vec(args.at) if args.at else list(target)
    half = [args.radius, 0.0, 0.0]
    stroke = {
        "cmd": "brush.stroke",
        "from": [centre[i] - half[i] for i in range(3)],
        "to": [centre[i] + half[i] for i in range(3)],
        "sdfType": 0,
        "mode": args.brush_mode,
        "layer": args.layer,
        "radius": args.radius,
        "minSize": args.min_size,
    }
    print(f"applying {args.brush_mode} stroke layer={args.layer} radius={args.radius:g} at {fmt_vec(centre)}")
    # Record the log position before the command: the rebuild is debounced, so
    # the new publish can only appear after this offset (filtering on the
    # revision also rejects the base line if it lands in the same slice).
    offset = log_size(args.log)
    response = ws_command(args.url, stroke)
    if not response.get("ok", False):
        die(f"brush.stroke failed: {response.get('error', response)}", 1)

    # The edit only marks the table dirty; the rebuild is debounced, so poll for
    # a publish line that appears after the stroke returned.
    edit_publish = wait_for(
        lambda: next(
            (p for p in read_publishes(args.log, start=offset)
             if p["version"] != base_publish["version"]),
            None,
        ),
        args.timeout,
        0.5,
        "the second revision publish after the brush edit",
    )
    # Give the frame that consumes the new revision a chance to render before
    # the capture (the capture itself is synchronous once a frame is ready).
    time.sleep(args.settle)

    after = capture(args.url, os.path.join(out_dir, "after.png"), pose)
    visible = png_diff(before["path"], after["path"])

    slice_text = "\n".join(
        [base_publish["line"], edit_publish["line"]]
    ) + "\n"
    with open(os.path.join(out_dir, "log-slice.txt"), "w", encoding="utf-8") as handle:
        handle.write(slice_text)

    summary = {
        "mode": mode,
        "url": args.url,
        "log": args.log,
        "pose": pose_key,
        "health": health,
        "base_publish": base_publish,
        "edit_publish": edit_publish,
        "before": before,
        "after": after,
        "edit_visible": visible,
        "stroke": stroke,
    }
    write_json(os.path.join(out_dir, "summary.json"), summary)

    print()
    print(f"mode:            {mode}")
    print(f"base publish:    revision {base_publish['version']} upload={base_publish['path']} "
          f"{base_publish['ms']:.2f} ms hash={base_publish['hash'] or 'n/a'}")
    print(f"edit publish:    revision {edit_publish['version']} upload={edit_publish['path']} "
          f"{edit_publish['ms']:.2f} ms hash={edit_publish['hash'] or 'n/a'}")
    if visible:
        print(f"frame change:    mean={visible['mean']:.3f} differing={visible['differing_pct']:.2f}% "
              f"max={visible['max']:.0f}")
    print(f"artifacts:       {out_dir}")

    if edit_publish["path"] == "adopt":
        print()
        print("warning: the edit was adopted (the table bytes did not change); the page-diff path "
              "was not exercised. Aim the stroke with --at x,y,z at editable geometry.", file=sys.stderr)
    elif mode == "partial" and edit_publish["path"] != "partial":
        print()
        print(f"warning: expected upload=partial on this run but the renderer chose "
              f"upload={edit_publish['path']}; a node-count change (index-shifting splice) promotes "
              "the publish to the full gather. Try a smaller --radius or another --at.", file=sys.stderr)
    if visible and visible["differing_pct"] < args.min_change_pct:
        print()
        print(f"warning: the edit changed only {visible['differing_pct']:.2f}% of pixels "
              f"(< {args.min_change_pct:g}%); the stroke may be off-camera. "
              "Pass --at x,y,z with a point in view.", file=sys.stderr)
    return 0


def load_summary(path: str) -> dict:
    try:
        with open(path, "r", encoding="utf-8") as handle:
            return json.load(handle)
    except (OSError, ValueError) as error:
        die(f"cannot read summary {path}: {error}")


def cmd_compare(args) -> int:
    dirs = {}
    for mode in ("partial", "full"):
        path = os.path.join(args.out_root, args.partial if mode == "partial" else args.full)
        summary_path = os.path.join(path, "summary.json")
        if not os.path.isfile(summary_path):
            die(f"missing {summary_path}; run `run` for the {mode} configuration first")
        summary = load_summary(summary_path)
        if summary.get("mode") != mode:
            die(f"{summary_path} is a {summary.get('mode')} run, expected {mode}")
        summary["dir"] = path
        dirs[mode] = summary

    partial = dirs["partial"]
    full = dirs["full"]
    problems = []
    notes = []

    partial_base = partial["base_publish"]
    full_base = full["base_publish"]
    partial_edit = partial["edit_publish"]
    full_edit = full["edit_publish"]

    if partial["pose"] != full["pose"]:
        problems.append("the two runs used different capture cameras; rerun both with the same --pos/--target/--fov")
    # The first revision is always a full host upload; both runs must have
    # started from the same table for the second-revision comparison to mean
    # anything.
    for mode, base in (("partial", partial_base), ("full", full_base)):
        if base["path"] not in ("full", "full-legacy"):
            problems.append(
                f"the first revision of the {mode} run was upload={base['path']} instead of full"
            )
    if partial_base["nodes"] != full_base["nodes"] or partial_base["roots"] != full_base["roots"]:
        problems.append(
            "the two runs did not start from the same table: "
            f"partial {partial_base['nodes']} nodes/{partial_base['roots']} roots vs "
            f"full {full_base['nodes']} nodes/{full_base['roots']} roots"
        )
    if partial_base["hash"] and full_base["hash"] and partial_base["hash"] != full_base["hash"]:
        problems.append(
            f"first-revision table hash differs: partial {partial_base['hash']} vs full {full_base['hash']}"
        )
    if partial_edit["nodes"] != full_edit["nodes"]:
        problems.append(f"node count differs: partial {partial_edit['nodes']} vs full {full_edit['nodes']}")
    if partial_edit["roots"] != full_edit["roots"]:
        problems.append(f"root count differs: partial {partial_edit['roots']} vs full {full_edit['roots']}")
    if partial_edit["hash"] and full_edit["hash"]:
        if partial_edit["hash"] != full_edit["hash"]:
            problems.append(
                f"table hash differs: partial {partial_edit['hash']} vs full {full_edit['hash']}"
            )
    elif not args.allow_missing_hash:
        problems.append(
            "no table hash in at least one run; rerun both with VULKAN_OCTREE_PUBLISH_HASH=1 "
            "or pass --allow-missing-hash to compare frames/counters only"
        )

    if partial_edit["path"] != "partial":
        problems.append(
            f"the default run published upload={partial_edit['path']} instead of partial "
            "(the 64 KiB page-diff path was not exercised)"
        )
    if full_edit["path"] not in ("full", "full-legacy"):
        problems.append(
            f"the control run published upload={full_edit['path']} instead of full "
            "(is VULKAN_OCTREE_PARTIAL_UPLOAD=0 set?)"
        )

    diff = png_diff(
        os.path.join(partial["dir"], "after.png"),
        os.path.join(full["dir"], "after.png"),
    )
    if diff is None:
        notes.append("frame diff unavailable (scripts/png_diff.py missing or failed)")
    elif diff["mean"] > args.max_mean_diff:
        problems.append(
            f"post-edit frames differ: mean={diff['mean']:.3f} > --max-mean-diff {args.max_mean_diff:g} "
            f"(differing {diff['differing_pct']:.2f}%, max {diff['max']:.0f})"
        )

    print(f"revision {partial_base['version']} (first revision, both runs):")
    print(f"  path:      {partial_base['path']} / {full_base['path']}  "
          f"{partial_base['ms']:.2f} / {full_base['ms']:.2f} ms")
    print(f"  hash:      {partial_base['hash'] or 'n/a'} / {full_base['hash'] or 'n/a'}")
    print(f"  nodes/roots: {partial_base['nodes']} / {partial_base['roots']}")
    print(f"revision {partial_edit['version']} on the partial run:")
    print(f"  path:      partial  {partial_edit['ms']:.2f} ms")
    print(f"  hash:      {partial_edit['hash'] or 'n/a'}")
    print(f"  nodes/roots: {partial_edit['nodes']} / {partial_edit['roots']}")
    print(f"  log:       {partial_edit['line']}")
    print(f"revision {full_edit['version']} on the full-control run:")
    print(f"  path:      {full_edit['path']}  {full_edit['ms']:.2f} ms")
    print(f"  hash:      {full_edit['hash'] or 'n/a'}")
    print(f"  nodes/roots: {full_edit['nodes']} / {full_edit['roots']}")
    print(f"  log:       {full_edit['line']}")
    if diff:
        print(
            f"post-edit frame: mean={diff['mean']:.3f} differing={diff['differing_pct']:.2f}% "
            f"max={diff['max']:.0f} (limit mean <= {args.max_mean_diff:g})"
        )
    if args.max_partial_ms and partial_edit["ms"] > args.max_partial_ms:
        notes.append(
            f"partial publish took {partial_edit['ms']:.2f} ms (> --max-partial-ms {args.max_partial_ms:g})"
        )
    for note in notes:
        print(f"note: {note}")

    sys.stdout.flush()
    if problems:
        print()
        for problem in problems:
            print(f"FAIL: {problem}", file=sys.stderr)
        return 1
    print()
    print("OK: the second revision matches the full-upload control by table hash and counters")
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Verify the OctreeRaymarchRenderer 64 KiB page-diff publish on a second revision (T8)",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)
    default_url = os.environ.get("AGENT_URL", "http://127.0.0.1:8090")

    run = subparsers.add_parser("run", help="apply one brush edit and record the second publish")
    run.add_argument("--url", default=default_url,
                     help="agent server base URL (default: %(default)s)")
    run.add_argument("--log", default=os.path.join(ROOT, "logs", "run.log"),
                     help="app log written by make serve (default: %(default)s)")
    run.add_argument("--label", help="artifact directory name (default: the detected mode)")
    run.add_argument("--out-root", default=os.path.join(ROOT, "logs", "octree_partial_publish"),
                     help="artifact root (default: %(default)s)")
    run.add_argument("--expect", choices=["partial", "full", "any"], default="any",
                     help="fail when the log's upload mode differs (default: %(default)s)")
    run.add_argument("--at", help="stroke centre x,y,z (default: the capture look-at target)")
    run.add_argument("--pos", help="capture camera position x,y,z (default: /state)")
    run.add_argument("--target", help="capture look-at target x,y,z (default: camera forward * --distance)")
    run.add_argument("--distance", type=float, default=200.0,
                     help="default look-at distance along the camera forward (default: %(default)s)")
    run.add_argument("--fov", type=float, help="capture vertical FOV (default: /state)")
    run.add_argument("--radius", type=float, default=24.0, help="stroke radius in world units (default: %(default)s)")
    run.add_argument("--min-size", type=float, default=4.0, help="octree sampling size (default: %(default)s)")
    run.add_argument("--layer", type=int, default=0, help="target layer index (default: %(default)s)")
    run.add_argument("--brush-mode", choices=["add", "remove", "paint"], default="add",
                     help="brush mode (default: %(default)s)")
    run.add_argument("--settle", type=float, default=1.0,
                     help="seconds to wait after the publish before the capture (default: %(default)s)")
    run.add_argument("--timeout", type=float, default=180.0,
                     help="seconds to wait for content/publish (default: %(default)s)")
    run.add_argument("--min-change-pct", type=float, default=0.05,
                     help="warn when the edit changed fewer pixels (default: %(default)s%%)")
    run.set_defaults(func=cmd_run)

    compare = subparsers.add_parser("compare", help="compare a partial run with the full control")
    compare.add_argument("--url", default=default_url,
                         help="agent server base URL (unused; kept for symmetry)")
    compare.add_argument("--out-root", default=os.path.join(ROOT, "logs", "octree_partial_publish"),
                         help="artifact root (default: %(default)s)")
    compare.add_argument("--partial", default="partial", help="partial artifact directory (default: %(default)s)")
    compare.add_argument("--full", default="full", help="full-control artifact directory (default: %(default)s)")
    compare.add_argument("--max-mean-diff", type=float, default=3.0,
                         help="allowed mean channel diff between the two post-edit frames (default: %(default)s)")
    compare.add_argument("--max-partial-ms", type=float, default=0.0,
                         help="warn above this partial publish time in ms (0 = no budget check)")
    compare.add_argument("--allow-missing-hash", action="store_true",
                         help="compare without VULKAN_OCTREE_PUBLISH_HASH=1 table hashes")
    compare.set_defaults(func=cmd_compare)

    args = parser.parse_args()
    try:
        raise SystemExit(args.func(args))
    except urllib.error.HTTPError as error:
        print(error.read().decode(errors="replace"), file=sys.stderr)
        raise SystemExit(1)
    except urllib.error.URLError as error:
        print(f"cannot reach {args.url}: {error}", file=sys.stderr)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
