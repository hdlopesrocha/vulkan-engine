#!/usr/bin/env python3
"""Leaf-card overdraw heatmap for the Main cork forest view.

Reads the debug dump written by FoliageRenderer when VULKAN_DUMP_FOLIAGE is
set (instances .bin, per-frame params .txt and the camera view-projection .vp)
and replays the card quads on the CPU with the same distance/LOD/fade rules
and the atlas alpha cutout. The result is a per-pixel card-layer overdraw
count, normalised to the observed maximum ("maximal" normalisation).

Default mode replays what the captured frame actually drew: the first
`visible` instances, the captured distance cull and the per-instance LOD rank
limit. `--maximal` ignores those capture-time limits and rasterises every card
in the dump, which is the worst-case overdraw map for the same camera.

Usage:
  python3 docs/reports/renderdoc/tools/overdraw_heatmap.py <dump_prefix> \
      [--screenshot path] [--out figures/iteration4/overdraw_cork.png]
  python3 docs/reports/renderdoc/tools/overdraw_heatmap.py <dump_prefix> --maximal \
      [--screenshot path] [--out figures/iteration4/overdraw_cork_maximal.png]
"""
import argparse
import os
import struct
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))))
ATLAS_COLOR = os.path.join(ROOT, "assets", "textures", "foliage", "atlas",
                           "leaf_atlas_color.png")
ATLAS_PARAMS = os.path.join(ROOT, "assets", "textures", "foliage", "atlas",
                            "leaf_atlas_params.png")
CELL = 512
ATLAS_COLS = 4
CELL_COUNT = 6

# Vertex-input component layout (foliage::FoliageInstance, 80 bytes).
FLOATS = 20


def read_dump(prefix):
    raw = open(prefix + ".bin", "rb").read()
    count = struct.unpack_from("<I", raw, 0)[0]
    data = np.frombuffer(raw, dtype="<f4", count=count * FLOATS, offset=4)
    inst = data.reshape(count, FLOATS)
    vp = np.fromfile(prefix + ".vp", dtype="<f4")
    if vp.size != 16:
        raise SystemExit("bad .vp dump: %d floats" % vp.size)
    params = {}
    for token in open(prefix + ".txt").read().split():
        key, _, value = token.partition("=")
        params[key] = value
    return inst, vp.reshape(4, 4).T, params


def camera_from_matrix(m):
    # Camera centre is the right null vector of the 3x4 projective matrix.
    _, _, vt = np.linalg.svd(m)
    c = vt[-1]
    return c[:3] / c[3]


def load_alpha_cutout():
    color = np.asarray(Image.open(ATLAS_COLOR).convert("RGBA"),
                       dtype=np.float32) / 255.0
    params = np.asarray(Image.open(ATLAS_PARAMS).convert("RGB"),
                        dtype=np.float32) / 255.0
    alpha = color[:, :, 3] * params[:, :, 2]
    return alpha


def card_axes(inst):
    axis_x = inst[:, 4:7]
    axis_y = inst[:, 8:11]
    n = np.linalg.norm(axis_x, axis=1, keepdims=True)
    axis_x = axis_x / np.maximum(n, 1e-8)
    axis_y = axis_y - axis_x * np.sum(axis_y * axis_x, axis=1, keepdims=True)
    n = np.linalg.norm(axis_y, axis=1, keepdims=True)
    axis_y = axis_y / np.maximum(n, 1e-8)
    return axis_x, axis_y


def rasterize(inst, m, visible, cull, cutoff, width, height, alpha_atlas,
              maximal=False):
    center = inst[:, 0:3]
    size0 = inst[:, 3] * np.clip(inst[:, 19], 0.0, 1.0)
    axis_x, axis_y = card_axes(inst)
    cam = camera_from_matrix(m)
    dist = np.linalg.norm(center - cam, axis=1)
    packed = np.rint(inst[:, 15]).astype(np.int32)
    cell = np.clip(packed & 0x7, 0, CELL_COUNT - 1)
    rank = (packed >> 3) & 0xF

    f = abs(m[1, 1])
    proj_h = 0.5 * size0 * f / np.maximum(dist, 1e-3)
    limit = np.where(proj_h < 0.003, 4, np.where(proj_h < 0.010, 8, 16))

    size = size0.copy()
    if maximal:
        # Worst-case map: every instance in the dump, no distance fade, no
        # visible-count prefix and no LOD rank limit.
        keep = size0 > 1e-5
    else:
        if cull > 0:
            fade_range = max(cull * 0.08, 1.0)
            size *= np.clip((cull - dist) / fade_range, 0.0, 1.0)
        keep = ((np.arange(len(inst)) < visible) & (size0 > 1e-5) &
                ((cull <= 0) | (dist < cull)) & (rank < limit) &
                (size > 1e-5))
    idx = np.nonzero(keep)[0]

    counts = np.zeros((height, width), dtype=np.float32)
    covered = 0
    for i in idx:
        c = center[i]
        ax = axis_x[i] * (size[i] * 0.5)
        ay = axis_y[i] * (size[i] * 0.5)
        corners = np.array([c - ax - ay, c + ax - ay,
                            c + ax + ay, c - ax + ay])
        clip = np.concatenate([corners, np.ones((4, 1))], axis=1) @ m.T
        if np.any(clip[:, 3] <= 1e-4):
            continue
        ndc = clip[:, :3] / clip[:, 3:4]
        sx = (ndc[:, 0] * 0.5 + 0.5) * width
        sy = (ndc[:, 1] * 0.5 + 0.5) * height
        x0 = max(int(np.floor(sx.min())), 0)
        x1 = min(int(np.ceil(sx.max())) + 1, width)
        y0 = max(int(np.floor(sy.min())), 0)
        y1 = min(int(np.ceil(sy.max())) + 1, height)
        if x1 <= x0 or y1 <= y0:
            continue
        xs = np.arange(x0, x1, dtype=np.float32) + 0.5
        ys = np.arange(y0, y1, dtype=np.float32) + 0.5
        gx, gy = np.meshgrid(xs, ys)

        # Two triangles: (0,1,2) and (0,2,3), edge-function coverage.
        mask = np.zeros(gx.shape, dtype=bool)
        uvg = np.zeros(gx.shape + (2,), dtype=np.float32)
        for tri in ((0, 1, 2), (0, 2, 3)):
            a, b, d = tri
            x1_, y1_ = sx[a], sy[a]
            x2_, y2_ = sx[b], sy[b]
            x3_, y3_ = sx[d], sy[d]
            area = (x2_ - x1_) * (y3_ - y1_) - (y2_ - y1_) * (x3_ - x1_)
            if abs(area) < 1e-9:
                continue
            w0 = ((x2_ - gx) * (y3_ - gy) - (y2_ - gy) * (x3_ - gx)) / area
            w1 = ((x3_ - gx) * (y1_ - gy) - (y3_ - gy) * (x1_ - gx)) / area
            w2 = 1.0 - w0 - w1
            inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            mask |= inside
            # Corner UVs: (-,-)->(0,1), (+,-)->(1,1), (+,+)->(1,0), (-,+)->(0,0).
            uv = np.array([[0.0, 1.0], [1.0, 1.0], [1.0, 0.0], [0.0, 0.0]])
            u = w0 * uv[a, 0] + w1 * uv[b, 0] + w2 * uv[d, 0]
            v = w0 * uv[a, 1] + w1 * uv[b, 1] + w2 * uv[d, 1]
            uvg[..., 0] = np.where(inside, u, uvg[..., 0])
            uvg[..., 1] = np.where(inside, v, uvg[..., 1])

        if not mask.any():
            continue
        col = cell[i]
        cx = (col % ATLAS_COLS) * CELL
        cy = (col // ATLAS_COLS) * CELL
        px = np.clip((uvg[..., 0] * CELL).astype(np.int32), 0, CELL - 1)
        py = np.clip((uvg[..., 1] * CELL).astype(np.int32), 0, CELL - 1)
        alpha = alpha_atlas[cy + py, cx + px]
        mask &= alpha >= cutoff
        counts[y0:y1, x0:x1] += mask.astype(np.float32)
        covered += int(mask.sum())
    return counts, len(idx)


def heat_color(norm):
    # Turbo-like ramp (compact polynomial approximation of the matplotlib map).
    x = np.clip(norm, 0.0, 1.0)
    r = 0.1357 + 4.5974 * x - 3.9857 * x ** 2 + 0.9215 * x ** 3
    g = 0.0914 + 2.1852 * x + 1.7315 * x ** 2 - 1.9095 * x ** 3
    b = 0.1067 + 4.9016 * x - 9.7650 * x ** 2 + 4.7566 * x ** 3
    return np.clip(np.stack([r, g, b], axis=-1), 0.0, 1.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("prefix")
    ap.add_argument("--screenshot")
    ap.add_argument("--out", default=None)
    ap.add_argument("--overlay", default=None)
    ap.add_argument("--maximal", action="store_true",
                    help="ignore captured visible/cull/LOD limits; draw every "
                         "card in the dump (worst-case overdraw)")
    args = ap.parse_args()

    inst, m, params = read_dump(args.prefix)
    width, height = 1280, 720
    visible = int(params.get("visible", len(inst)))
    cull = float(params.get("cull", 0))
    cutoff = float(params.get("cutoff", 0.35))
    alpha_atlas = load_alpha_cutout()

    if args.maximal:
        visible = len(inst)
        cull = 0.0
    counts, drawn = rasterize(inst, m, visible, cull, cutoff, width, height,
                              alpha_atlas, maximal=args.maximal)
    max_count = float(counts.max())
    covered = counts[counts > 0]
    stats = {
        "mode": "maximal" if args.maximal else "rendered",
        "cards_total": len(inst),
        "cards_visible": visible,
        "cards_drawn": drawn,
        "max": max_count,
        "coverage_pct": 100.0 * covered.size / (width * height),
        "p50": float(np.percentile(covered, 50)) if covered.size else 0,
        "p90": float(np.percentile(covered, 90)) if covered.size else 0,
        "p99": float(np.percentile(covered, 99)) if covered.size else 0,
    }
    print(" ".join("%s=%s" % (k, (round(v, 3) if isinstance(v, float) else v))
                   for k, v in stats.items()))

    norm = counts / max(max_count, 1.0)
    rgb = heat_color(norm)
    # Dark background where nothing was drawn; keep the heat map readable.
    rgb[counts == 0] = np.array([0.04, 0.04, 0.05])
    out = args.out or os.path.join(ROOT, "docs", "renderdoc", "figures",
                                   "iteration4", "overdraw_cork.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    Image.fromarray((rgb * 255).astype(np.uint8)).save(out)
    print("wrote", out)

    if args.screenshot and args.overlay:
        shot = np.asarray(Image.open(args.screenshot).convert("RGB"),
                          dtype=np.float32) / 255.0
        if shot.shape[:2] != (height, width):
            shot = np.asarray(Image.fromarray(
                (shot * 255).astype(np.uint8)).resize((width, height)),
                dtype=np.float32) / 255.0
        alpha = np.clip(norm * 0.85, 0.0, 0.85)[..., None]
        alpha[counts == 0] = 0.0
        blend = shot * (1.0 - alpha) + rgb * alpha
        Image.fromarray((np.clip(blend, 0, 1) * 255).astype(np.uint8)).save(
            args.overlay)
        print("wrote", args.overlay)


if __name__ == "__main__":
    sys.exit(main())
