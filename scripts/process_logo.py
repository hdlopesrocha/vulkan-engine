#!/usr/bin/env python3
"""Build the 512x512 RGBA Vulkan Engine logo from its AI-generated master.

The artwork in ``assets/branding/logo-master.webp`` was generated with the
image model ``opencode/muse-image-2.0`` (prompt recorded in
``assets/branding/README.md``). The master carries the emblem on a dark navy
field. This script applies deterministic post-processing:

* square crop, resize and a subtle colour/contrast grade;
* background removal: key the navy field to alpha, keep the solid cyan SDF
  body fully opaque, un-premultiply foreground colours relative to the navy
  backdrop, and preserve the translucent cube linework and glow;
* a procedural organic outer alpha: an angular radial field with low-frequency
  lobes is domain-warped and eroded by multi-octave value-noise fBm, then
  passed through a smoothstep feather. The outermost pixels are hard-zeroed so
  the PNG is fully transparent at its border;
* trim the rendered artwork to its visible alpha bounds and re-centre it at a
  tight fill fraction of a fresh 512x512 canvas, so the emblem fills the icon
  with only a small balanced border at the same final image size.

Run from the repository root:
    python3 scripts/process_logo.py
    python3 scripts/process_logo.py --preview logs/logo/preview.png
"""

from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance

DEFAULT_INPUT = Path("assets/branding/logo-master.webp")
DEFAULT_OUTPUT = Path("assets/branding/logo.png")
FINAL_SIZE = 512
WORK_SIZE = 1024
# Fraction of the final square occupied by the trimmed artwork's longest side.
# Keep this high so the emblem fills the icon with only a small organic border.
CONTENT_FILL = 1.0

# Square crop in 1600x1600 master coordinates, centred on the emblem cluster
# (content bounding box is roughly x=193..1480, y=120..1442).
MASTER_SIZE = 1600
CROP_BOX_1600 = (61, 12, 1599, 1550)

# Median colour of the master's navy backdrop, measured on its outer border.
NAVY_BACKGROUND = np.array([0.0, 13.0, 45.0])

# Keying ramps: below KEY_LO is background grain; above KEY_HI is solid art.
# The cyan body thresholds lift the dark shaded SDF surface to full opacity
# without promoting navy pixels (open background has G < 20 and B < 52).
KEY_LO = 8.0
KEY_HI = 48.0
BODY_GREEN_LO = 22.0
BODY_GREEN_HI = 32.0
BODY_BLUE_LO = 48.0
BODY_BLUE_HI = 58.0
COLOR_DIVISOR_FLOOR = 0.25


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def hash2(ix: np.ndarray, iy: np.ndarray, seed: int) -> np.ndarray:
    """Deterministic 2D integer lattice hash mapped to [0, 1]."""
    h = (
        ix.astype(np.uint64) * np.uint64(374761393)
        + iy.astype(np.uint64) * np.uint64(668265263)
        + np.uint64(seed) * np.uint64(1442695041)
    ) & np.uint64(0xFFFFFFFF)
    h = ((h ^ (h >> np.uint64(13))) * np.uint64(1274126177)) & np.uint64(0xFFFFFFFF)
    h = h ^ (h >> np.uint64(16))
    return h.astype(np.float64) / 4294967295.0


def value_noise(x: np.ndarray, y: np.ndarray, seed: int) -> np.ndarray:
    xi = np.floor(x).astype(np.int64)
    yi = np.floor(y).astype(np.int64)
    xf = x - xi
    yf = y - yi
    u = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0)
    v = yf * yf * yf * (yf * (yf * 6.0 - 15.0) + 10.0)
    a = hash2(xi, yi, seed)
    b = hash2(xi + 1, yi, seed)
    c = hash2(xi, yi + 1, seed)
    d = hash2(xi + 1, yi + 1, seed)
    return (a * (1.0 - u) + b * u) * (1.0 - v) + (c * (1.0 - u) + d * u) * v


def fbm(x: np.ndarray, y: np.ndarray, octaves: int, seed: int) -> np.ndarray:
    total = np.zeros_like(x)
    amplitude = 1.0
    norm = 0.0
    frequency = 1.0
    for octave in range(octaves):
        total += amplitude * value_noise(
            x * frequency + 17.3 * octave, y * frequency - 9.7 * octave, seed + 101 * octave
        )
        norm += amplitude
        amplitude *= 0.5
        frequency *= 2.03
    return total / norm


def organic_alpha(size: int) -> np.ndarray:
    """Irregular feathered outer border mask in [0, 1], on a size x size grid."""
    lin = (np.arange(size) + 0.5) / size
    x, y = np.meshgrid(lin * 2.0 - 1.0, lin * 2.0 - 1.0)

    # Domain warp turns the radial field into an irregular, non-circular blob.
    wx = x + 0.20 * (fbm(x * 1.45 + 3.1, y * 1.45 - 1.4, 3, seed=11) - 0.5)
    wy = y + 0.20 * (fbm(x * 1.45 - 5.6, y * 1.45 + 2.8, 3, seed=37) - 0.5)
    theta = np.arctan2(wy, wx)
    radius = np.hypot(wx, wy)

    # Angular lobes plus low-frequency circumferential fBm make the silhouette
    # asymmetric; fine fBm erodes the feather like a procedural SDF boundary.
    base_radius = (
        0.885
        + 0.042 * np.cos(2.0 * theta + 0.55)
        + 0.030 * np.cos(3.0 * theta - 1.15)
        + 0.020 * np.cos(5.0 * theta + 2.05)
        + 0.010 * np.sin(7.0 * theta + 0.25)
    )
    radial_lobes = 0.125 * (
        fbm(np.cos(theta) * 1.2 + 4.0, np.sin(theta) * 1.2 - 2.5, 3, seed=7) - 0.5
    )
    edge_erosion = 0.085 * (fbm(x * 4.6 + 1.3, y * 4.6 + 7.2, 4, seed=23) - 0.5)
    field = base_radius + radial_lobes + edge_erosion - radius
    alpha = smoothstep(-0.085, 0.085, field)

    # Hard zero on the outer frame, with a short shoulder into the organic fade.
    edge_distance = 1.0 - np.maximum(np.abs(x), np.abs(y))
    alpha *= smoothstep(0.015, 0.065, edge_distance)
    return alpha


def remove_navy_background(rgb: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Return (foreground RGB, alpha) for artwork on the navy master field."""
    excess = np.maximum(rgb - NAVY_BACKGROUND[None, None, :], 0.0)
    key_alpha = smoothstep(KEY_LO, KEY_HI, excess.max(axis=2))

    # Keep the shaded cyan/teal SDF body solid even where its dark surface is
    # close to the navy backdrop; background pixels stay far below these gates.
    body_alpha = smoothstep(BODY_GREEN_LO, BODY_GREEN_HI, rgb[:, :, 1]) * smoothstep(
        BODY_BLUE_LO, BODY_BLUE_HI, rgb[:, :, 2]
    )
    alpha = np.maximum(key_alpha, body_alpha)

    divisor = np.maximum(alpha, COLOR_DIVISOR_FLOOR)[:, :, None]
    foreground = NAVY_BACKGROUND[None, None, :] + (
        rgb - NAVY_BACKGROUND[None, None, :]
    ) / divisor
    return np.clip(foreground, 0.0, 255.0), alpha


def centre_trimmed_artwork(
    foreground: np.ndarray, alpha: np.ndarray, size: int, fill: float
) -> Image.Image:
    """Trim to the visible alpha bounds and centre the artwork on a new canvas."""
    # Premultiplied-alpha resize keeps soft cube/glow edges from picking up halos.
    alpha_u8 = np.clip(alpha * 255.0 + 0.5, 0, 255).astype(np.uint8)
    # Trim at a 3% alpha floor so the emblem fills the final canvas edge-to-edge
    # instead of reserving space for a sub-visible halo fringe.
    trim_mask = np.where(alpha_u8 >= 8, 255, 0).astype(np.uint8)
    bbox = Image.fromarray(trim_mask, "L").getbbox()
    if bbox is None:
        raise ValueError("rendered artwork has no visible pixels")
    left, top, right, bottom = bbox
    cropped_alpha = alpha[top:bottom, left:right]
    cropped_foreground = foreground[top:bottom, left:right]
    premultiplied = np.clip(cropped_foreground * cropped_alpha[:, :, None] + 0.5, 0, 255).astype(np.uint8)

    src_w, src_h = right - left, bottom - top
    scale = (size * fill) / max(src_w, src_h)
    dst_w = max(1, round(src_w * scale))
    dst_h = max(1, round(src_h * scale))

    pm_small = Image.fromarray(premultiplied, "RGB").resize((dst_w, dst_h), Image.Resampling.LANCZOS)
    alpha_small_img = Image.fromarray(
        np.clip(cropped_alpha * 255.0 + 0.5, 0, 255).astype(np.uint8), "L"
    ).resize((dst_w, dst_h), Image.Resampling.LANCZOS)

    alpha_small = np.asarray(alpha_small_img).astype(np.float64)
    alpha_small[alpha_small <= 2] = 0
    pm_small_arr = np.asarray(pm_small).astype(np.float64)
    rgb_small = np.zeros_like(pm_small_arr)
    visible = alpha_small > 0
    rgb_small[visible] = np.clip(
        pm_small_arr[visible] * (255.0 / alpha_small[visible, None]), 0, 255
    )

    canvas = np.zeros((size, size, 4), dtype=np.uint8)
    x0 = (size - dst_w) // 2
    y0 = (size - dst_h) // 2
    canvas[y0 : y0 + dst_h, x0 : x0 + dst_w, :3] = np.clip(rgb_small + 0.5, 0, 255).astype(np.uint8)
    canvas[y0 : y0 + dst_h, x0 : x0 + dst_w, 3] = np.clip(alpha_small + 0.5, 0, 255).astype(np.uint8)

    # Re-centre on the visible alpha bounds so left/right and top/bottom padding
    # match after the fringe threshold above.
    visible_ys, visible_xs = np.where(canvas[:, :, 3] > 0)
    vis_left, vis_right = int(visible_xs.min()), int(visible_xs.max()) + 1
    vis_top, vis_bottom = int(visible_ys.min()), int(visible_ys.max()) + 1
    dx = round((size - (vis_right - vis_left)) / 2) - vis_left
    dy = round((size - (vis_bottom - vis_top)) / 2) - vis_top
    if dx or dy:
        canvas = np.roll(canvas, (dy, dx), axis=(0, 1))

    # Guarantee a fully transparent outer frame after resampling and centring.
    canvas[0, :, 3] = 0
    canvas[-1, :, 3] = 0
    canvas[:, 0, 3] = 0
    canvas[:, -1, 3] = 0
    return Image.fromarray(canvas, "RGBA")


def build_logo(input_path: Path, output_path: Path, size: int, work_size: int) -> Image.Image:
    master = Image.open(input_path).convert("RGB")
    if master.width != master.height:
        raise ValueError(f"expected a square master, got {master.size}")
    scale = master.width / MASTER_SIZE
    box = tuple(round(v * scale) for v in CROP_BOX_1600)
    crop = master.crop(box)

    rgb_work = crop.resize((work_size, work_size), Image.Resampling.LANCZOS)
    rgb_work = ImageEnhance.Color(rgb_work).enhance(1.06)
    rgb_work = ImageEnhance.Contrast(rgb_work).enhance(1.04)

    foreground, alpha = remove_navy_background(np.asarray(rgb_work).astype(np.float64))
    alpha *= organic_alpha(work_size)

    logo = centre_trimmed_artwork(foreground, alpha, size, CONTENT_FILL)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    logo.save(output_path, optimize=True)
    return logo


def save_preview(logo: Image.Image, path: Path) -> None:
    """Contact sheet over dark navy, transparency checker and white."""
    w, h = logo.size
    sheet = Image.new("RGB", (w * 3, h))
    draw = ImageDraw.Draw(sheet)
    draw.rectangle([0, 0, w, h], fill=(7, 17, 28))
    for yy in range(0, h, 16):
        for xx in range(0, w, 16):
            c = (205, 210, 215) if ((xx // 16 + yy // 16) % 2 == 0) else (150, 156, 163)
            draw.rectangle([w + xx, yy, w + xx + 15, yy + 15], fill=c)
    draw.rectangle([w * 2, 0, w * 3, h], fill=(255, 255, 255))
    for index in range(3):
        sheet.paste(logo, (index * w, 0), logo)
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--size", type=int, default=FINAL_SIZE, help="square output edge in pixels")
    parser.add_argument("--work-size", type=int, default=WORK_SIZE, help="supersampled keying/mask working edge")
    parser.add_argument("--preview", type=Path, default=None, help="optional 3-background contact sheet path")
    args = parser.parse_args()

    logo = build_logo(args.input, args.output, args.size, args.work_size)
    if args.preview is not None:
        save_preview(logo, args.preview)
    a = np.asarray(logo.getchannel("A"))
    print(f"wrote {args.output} ({logo.width}x{logo.height} RGBA, {logo.mode})")
    print(
        "alpha: "
        f"opaque={(a == 255).mean() * 100:.1f}% "
        f"semi={((a > 0) & (a < 255)).mean() * 100:.1f}% "
        f"transparent={(a == 0).mean() * 100:.1f}% "
        f"border_max={max(a[0, :].max(), a[-1, :].max(), a[:, 0].max(), a[:, -1].max())}"
    )


if __name__ == "__main__":
    main()
