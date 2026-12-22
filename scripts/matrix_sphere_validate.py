#!/usr/bin/env python3
"""Pixel-level GPU validation for the Matrix Digital Rain Sphere previews.

Reads the Maximum-quality preview PNGs rendered by scripts/test_matrix_sphere.sh
under logs/matrix-sphere/gpu/ and verifies:
  * isolated near-black background, green sphere/glyphs and 60-70% framing
  * glyph visibility inside the sphere
  * real glyph-shadow contribution (normal vs shadows disabled) that darkens
    illuminated shell areas while emission remains visible
  * sphere-sourced lens flare outside the silhouette (horizontal streak/glow)
  * glyph/source-mask isolation: disabling glyphs does not change the flare
    outside the sphere; the flare remains present without glyphs
  * deterministic direct-seek repeatability (normal vs repeat pixel-identical)
"""
from __future__ import annotations

import glob
import os
import sys
from pathlib import Path

import numpy as np
from PIL import Image

CHECKS = 0
FAILURES = 0


def check(cond: bool, message: str) -> None:
    global CHECKS, FAILURES
    CHECKS += 1
    if not cond:
        FAILURES += 1
        print(f"FAIL: {message}")


def load_rgb(directory: Path, name: str) -> np.ndarray:
    candidates = sorted(glob.glob(str(directory / name / "*.png")))
    if not candidates:
        raise SystemExit(f"missing preview PNG for '{name}' in {directory / name}")
    img = Image.open(candidates[0]).convert("RGB")
    arr = np.asarray(img, dtype=np.float32) / 255.0
    return arr


def luminance(rgb: np.ndarray) -> np.ndarray:
    return 0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: matrix_sphere_validate.py <gpu-preview-dir>", file=sys.stderr)
        return 2
    root = Path(sys.argv[1])
    normal = load_rgb(root, "normal")
    repeat = load_rgb(root, "repeat")
    no_shadows = load_rgb(root, "no_shadows")
    no_flare = load_rgb(root, "no_flare")
    no_glyphs = load_rgb(root, "no_glyphs")
    no_glyphs_no_flare = load_rgb(root, "no_glyphs_no_flare")

    h, w = normal.shape[:2]
    check((w, h) == (1280, 720), f"preview resolution is 1280x720 (got {w}x{h})")
    for name, img in (("repeat", repeat), ("no_shadows", no_shadows),
                      ("no_flare", no_flare), ("no_glyphs", no_glyphs),
                      ("no_glyphs_no_flare", no_glyphs_no_flare)):
        check(img.shape == normal.shape, f"{name} has the same extent")

    lum = luminance(normal)
    lum_nf = luminance(no_flare)
    lum_ns = luminance(no_shadows)
    lum_ng = luminance(no_glyphs)
    lum_ngnf = luminance(no_glyphs_no_flare)

    # Isolated near-black background: frame corners stay very dark.
    corner = np.concatenate([
        lum_nf[:80, :80].ravel(), lum_nf[:80, -80:].ravel(),
        lum_nf[-80:, :80].ravel(), lum_nf[-80:, -80:].ravel()])
    check(float(corner.mean()) < 0.16 and float(corner.max()) < 0.32,
          f"background corners are near-black (mean={corner.mean():.4f}, max={corner.max():.4f})")

    # Detect the sphere silhouette from the flare-disabled frame (green rim,
    # yellow-green glyphs and shell emission against the dark stage).
    r_nf, g_nf, b_nf = no_flare[..., 0], no_flare[..., 1], no_flare[..., 2]
    green_mask = (g_nf > 0.16) & (g_nf > r_nf * 1.18) & (g_nf > b_nf * 1.06)
    ys, xs = np.nonzero(green_mask)
    check(xs.size > 500, f"sphere/glyph green pixels detected ({xs.size})")
    if xs.size == 0:
        print("cannot continue without green pixels")
        return 1
    x0, x1 = np.percentile(xs, [0.3, 99.7])
    y0, y1 = np.percentile(ys, [0.3, 99.7])
    diameter_x = float(x1 - x0 + 1.0)
    diameter_y = float(y1 - y0 + 1.0)
    cx = 0.5 * float(x0 + x1)
    cy = 0.5 * float(y0 + y1)
    radius_px = max(diameter_x, diameter_y) * 0.5
    height_fraction = diameter_y / float(h)
    check(0.56 <= height_fraction <= 0.76,
          f"sphere occupies ~60-70% of image height (detected {height_fraction:.3f})")
    check(abs(cx - 0.5 * w) < 0.09 * w and abs(cy - 0.5 * h) < 0.09 * h,
          f"sphere is centred (cx={cx:.1f}, cy={cy:.1f})")
    check(abs(diameter_x - diameter_y) < 0.12 * max(diameter_x, diameter_y),
          f"silhouette is circular (dx={diameter_x:.1f}, dy={diameter_y:.1f})")

    yy, xx = np.mgrid[0:h, 0:w]
    dist = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    inside = dist < radius_px * 0.92
    outer = dist > radius_px * 1.04
    ring = (dist > radius_px * 1.04) & (dist < radius_px * 1.8)

    # Green luminous content inside the sphere + fine glyph detail.
    check(float(lum[inside].mean()) > 0.025,
          f"sphere interior is luminous (mean={lum[inside].mean():.4f})")
    check(float(g_nf[inside].mean()) > float(r_nf[inside].mean()) * 1.15 and
          float(g_nf[inside].mean()) > float(b_nf[inside].mean()) * 1.04,
          "sphere interior is green-dominant")
    bright_glyph_pixels = int(((lum[inside] > 0.55) &
                               (normal[..., 1][inside] > 0.55)).sum())
    check(bright_glyph_pixels > 250,
          f"bright glyph pixels are visible inside the sphere ({bright_glyph_pixels})")
    check(float(lum[inside].std()) > 0.04,
          f"glyph volume creates strong tonal detail (std={lum[inside].std():.4f})")

    # Glyphs visible: visibility must strongly change when glyphs are disabled.
    glyph_diff = np.abs(normal - no_glyphs).max(axis=2)
    glyph_changed = inside & (glyph_diff > 0.025)
    check(int(glyph_changed.sum()) > 1000,
          f"glyph layer visibly contributes inside the sphere ({int(glyph_changed.sum())} px)")

    # Real shadow contribution: enabling glyph shadows darkens illuminated shell
    # areas but emission remains visible (not blacked out).
    shadow_diff = lum_ns - lum
    shadow_changed = inside & (shadow_diff > 0.012)
    shadow_fraction = float(shadow_changed.sum()) / float(max(inside.sum(), 1))
    check(int(shadow_changed.sum()) > 120 and shadow_fraction < 0.85,
          f"glyph shadows affect a localized shell region ({int(shadow_changed.sum())} px, {shadow_fraction:.3f})")
    if shadow_changed.any():
        mean_darken = float(shadow_diff[shadow_changed].mean())
        check(mean_darken > 0.012,
              f"enabling glyph shadows darkens lit shell pixels (mean={mean_darken:.4f})")
        kept_emission = float(lum[shadow_changed].mean())
        check(kept_emission > 0.02,
              f"shell/glyph emission remains visible in shadowed regions (mean={kept_emission:.4f})")

    # Lens flare: sphere-sourced glow/streak outside the silhouette.
    flare_diff = np.clip(lum - lum_nf, 0.0, 1.0)
    flare_outer = outer & (flare_diff > 0.01)
    check(int(flare_outer.sum()) > 150,
          f"lens flare adds visible light outside the sphere ({int(flare_outer.sum())} px)")
    if flare_outer.any():
        mean_gain = float(flare_diff[flare_outer].mean())
        check(mean_gain > 0.01, f"lens flare is visible (mean gain={mean_gain:.4f})")
        fy, fx = np.nonzero(flare_outer)
        fw = float(fx.max() - fx.min() + 1)
        fh = float(fy.max() - fy.min() + 1)
        check(fw > fh * 1.15,
              f"anamorphic streak extends horizontally (bbox {fw:.0f}x{fh:.0f})")
        # Ghost/halo energy along the source-to-centre optical axis outside.
        axis_hits = flare_outer & (np.abs(yy - cy) < 0.28 * radius_px)
        check(int(axis_hits.sum()) > 20,
              "lens flare contributes on the optical axis (glow/halos/ghosts)")
    # Flare must not be triggered by glyph pixels: disabling glyphs leaves the
    # outside-sphere flare identical, and the flare still exists without glyphs.
    isolation_outer = np.abs(normal - no_glyphs).max(axis=2)
    check(float(isolation_outer[outer].mean()) < 0.004 and
          float(isolation_outer[outer].max()) < 0.035,
          f"glyphs never contribute to the outside-sphere flare/source mask "
          f"(mean={float(isolation_outer[outer].mean()):.5f}, max={float(isolation_outer[outer].max()):.4f})")
    flare_ng = np.clip(lum_ng - lum_ngnf, 0.0, 1.0)
    ng_outer = outer & (flare_ng > 0.01)
    check(int(ng_outer.sum()) > 100,
          f"sphere lens flare remains present without glyphs ({int(ng_outer.sum())} px)")
    check(float(np.abs(flare_diff[ring] - flare_ng[ring]).mean()) < 0.004,
          "flare spatial distribution is independent of the glyph layer")
    # Lens flare color is restrained green/cyan (not neutral white cards).
    flare_rgb = np.clip(normal - no_flare, 0.0, 1.0)
    if flare_outer.any():
        mean_rgb = flare_rgb[flare_outer].mean(axis=0)
        check(float(mean_rgb[1]) > float(mean_rgb[0]) * 1.15,
              f"lens flare is green/cyan dominant (rgb={mean_rgb.round(3)})")

    # Deterministic direct seek: re-rendering the same absolute frame yields an
    # identical image (no wall-clock, accumulated state or random jitter).
    check(np.array_equal(normal, repeat),
          "direct-seek frame 60 repeats pixel-identically")

    if FAILURES == 0:
        print(f"PASS: Matrix Sphere GPU preview validation ({CHECKS} checks)")
        print(f"  sphere: centre=({cx:.1f},{cy:.1f}) diameter=({diameter_x:.1f},{diameter_y:.1f}) "
              f"height_fraction={height_fraction:.3f}")
        print(f"  glyphs visible px={int(glyph_changed.sum())}, bright={bright_glyph_pixels}; "
              f"shadow changed px={int(shadow_changed.sum())} fraction={shadow_fraction:.3f}")
        print(f"  flare outer px={int(flare_outer.sum())} no-glyph outer px={int(ng_outer.sum())}")
        return 0
    print(f"FAIL: Matrix Sphere GPU preview validation ({FAILURES} failures / {CHECKS} checks)")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
