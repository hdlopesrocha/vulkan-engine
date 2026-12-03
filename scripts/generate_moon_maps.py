#!/usr/bin/env python3
"""Generate the lunar normal and packed surface maps from NASA LOLA elevation.

Input:  textures/sky/moon/ldem_3_8bit.jpg  (NASA CGI Moon Kit displacement)
Output: textures/sky/moon/moon_normal.png
        textures/sky/moon/moon_surface.png

The normal map is tangent-space for the shader's east/north tangent basis:
x = -dh/du, y = +dh/dv, z = 1. The packed surface map stores
R = roughness, G = ambient occlusion, B = height.

Requires ImageMagick (`convert`) and numpy. Run from the repository root:
    python3 scripts/generate_moon_maps.py
"""
from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "textures/sky/moon/ldem_3_8bit.jpg"
OUT_NORMAL = ROOT / "textures/sky/moon/moon_normal.png"
OUT_SURFACE = ROOT / "textures/sky/moon/moon_surface.png"
W, H = 2048, 1024
NORMAL_STRENGTH = 12.0


def main() -> None:
    if not SRC.exists():
        raise SystemExit(f"missing {SRC}")

    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        raw = tmp / "height.gray"
        subprocess.run(
            ["convert", str(SRC), "-resize", f"{W}x{H}!", "-colorspace", "Gray",
             "-depth", "8", f"gray:{raw}"],
            check=True,
        )
        height = np.fromfile(raw, dtype=np.uint8).reshape(H, W).astype(np.float32) / 255.0

        # u increases east, v increases south (image rows).
        dhdu = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
        dhdv = np.zeros_like(height)
        dhdv[1:-1, :] = (height[2:, :] - height[:-2, :]) * 0.5
        dhdv[0, :] = height[1, :] - height[0, :]
        dhdv[-1, :] = height[-1, :] - height[-2, :]

        nx = -dhdu * NORMAL_STRENGTH
        ny = dhdv * NORMAL_STRENGTH
        nz = np.ones_like(height)
        length = np.sqrt(nx * nx + ny * ny + nz * nz)
        normal = np.stack(
            [nx / length * 0.5 + 0.5,
             ny / length * 0.5 + 0.5,
             nz / length * 0.5 + 0.5,
             np.ones_like(height)],
            axis=-1,
        )
        normal_u8 = np.clip(normal * 255.0 + 0.5, 0, 255).astype(np.uint8)
        normal_rgba = tmp / "normal.rgba"
        normal_u8.tofile(normal_rgba)
        subprocess.run(
            ["convert", "-size", f"{W}x{H}", "-depth", "8", f"rgba:{normal_rgba}",
             "-strip", str(OUT_NORMAL)],
            check=True,
        )

        roughness = np.clip(0.88 + 0.08 * (1.0 - height), 0.0, 1.0)
        ao = np.clip(0.65 + 0.35 * height, 0.0, 1.0)
        surface = np.stack(
            [roughness, ao, height, np.ones_like(height)], axis=-1
        )
        surface_u8 = np.clip(surface * 255.0 + 0.5, 0, 255).astype(np.uint8)
        surface_rgba = tmp / "surface.rgba"
        surface_u8.tofile(surface_rgba)
        subprocess.run(
            ["convert", "-size", f"{W}x{H}", "-depth", "8", f"rgba:{surface_rgba}",
             "-strip", str(OUT_SURFACE)],
            check=True,
        )

    print(f"wrote {OUT_NORMAL.relative_to(ROOT)} and {OUT_SURFACE.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
