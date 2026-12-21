#!/usr/bin/env python3
"""Generate the green-screen Animation Studio branding banner video.

The 4 s, 1280x720, 30 FPS clip is a seamless procedural loop on a pure #00FF00
chroma-key field. Bottom-left holds the engine branding as an actual 3D scene:

* **3D octree + SDF logo** - a smooth-union wobbly SDF blob (breathing
  ellipsoid plus heavily smooth-blended lobes, inspired by the original logo)
  is sphere-traced as blue frosted glass with blurred internal glow, Fresnel
  sky/light reflections and broad soft specular highlights, carrying a
  surface-following 3D plasma Voronoi texture (F2-F1 cell borders + cell tones
  with plasma domain warp) and plasma pulsed wavefront/ring lines generated
  from the camera view direction. An extra-soft, wide tunnel aligned with the
  active laser ray is smoothly carved out of the blob and heals over the loop
  (amber-heated emissive smooth tunnel walls, raised cosine carve progress).
  Around it an adaptive octree is rebuilt every frame from the carved SDF
  corner signs: cells that touch the zero level set subdivide, corner nodes
  deform along the SDF gradient, interior-solid cells are skipped, and nodes
  along the laser tunnel shrink/retract or disappear as the ray removes
  material. Cube edges/faces crossed by the active wordmark plasma rays are
  warmed by a shared ray-light field, and cube vertices near a ray light up
  with warm halo + white-hot node glints (`text_ray_paths`,
  `octree_ray_light_field`).
* **Real smoothed 3D SDF wordmark with procedural volumetric material and
  octree cubes** - "developed by:" and "hdlopesrocha" use the smooth rounded
  Russo One font (no drop shadow, no dark keyline, no stacked slices). Each
  frame warps the exact 2D glyph SDF (Felzenszwalb EDT) with a column wave and
  travelling metaball bulges, converts it into a rounded-extrusion 3D SDF and
  sphere-traces it with real 3D normals and lighting. The material is
  procedural and volumetric: flowing 3D fBm strata/cell bands, cyan/teal
  gradient, key/specular/Fresnel lighting and raymarched volumetric lightning
  filaments integrated through the glyph depth with a soft glow bloom.
  Adaptive cube lattices rebuilt from the warped text SDF deform along its
  gradient and surround/overlay the glyphs with the logo's octree cube style.
* **Ray animation** - intense comet-like plasma rays are emitted across the
  "hdlopesrocha" wordmark glyphs (cool-white source glints, white-hot cores
  and amber/cyan curved trails) and stream into a luminous orb accumulating at
  the SDF-centre focus inside the soft carved hole; there is no standalone
  beam. Rays arc in from above and below into the orb while a deterministic
  per-spark arrival pulse makes the orb radius, core, bloom and flare swell as
  they are absorbed, looping seamlessly. The orb carries an emissive lens flare
  (inner core, warm bloom, anamorphic streaks, star needles and chromatic halo
  rings, plus larger ghost discs along the optic axis from the logo scene)
  while the tunnel walls glow emissive. Where these rays cross the adaptive
  octree they illuminate its cubes and nodes. Around the surface hole the
  carved rim keeps its pulsing flare, radial energy spikes and orbiting plasma
  embers.

Animation Studio's Video overlay layer composites this clip over final frames
with chroma-key enabled, removing the green backdrop in exported animations.

Run from the repository root (Python 3 + Pillow + NumPy + ffmpeg):

    python3 scripts/generate_branding_banner.py
"""

from __future__ import annotations

import argparse
import math
import multiprocessing
import shutil
import subprocess
import time
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

WIDTH, HEIGHT = 1280, 720
FPS = 30
DURATION = 4.0
FRAMES = int(round(FPS * DURATION))

# Active bottom-left region; everything outside is flat #00FF00 green.
ROI_X, ROI_Y = 0, 320
ROI_W, ROI_H = 1040, 400

GREEN = np.array([0.0, 1.0, 0.0], dtype=np.float32)
CYAN = np.array([0.22, 0.95, 1.00], dtype=np.float32)
TEAL = np.array([0.04, 0.56, 0.68], dtype=np.float32)
ICE = np.array([0.88, 0.99, 1.00], dtype=np.float32)
AMBER = np.array([1.00, 0.69, 0.26], dtype=np.float32)
WARM_WHITE = np.array([1.00, 0.96, 0.82], dtype=np.float32)
DEEP_NAVY = np.array([0.015, 0.11, 0.21], dtype=np.float32)

FONT_SMALL = Path("assets/fonts/RussoOne-Regular.ttf")
FONT_BOLD = Path("assets/fonts/RussoOne-Regular.ttf")

# ---------------------------------------------------------------------------
# 3D logo scene (ROI-local pixels; the logo occupies x 0..400, y 0..400).
# ---------------------------------------------------------------------------
LOGO_W, LOGO_H = 400, 400
LOGO_CX, LOGO_CY = 174.0, 224.0
LOGO_SCALE = 78.0


def normalize(v: np.ndarray) -> np.ndarray:
    v = np.asarray(v, dtype=np.float32)
    return v / np.linalg.norm(v)


# Orthographic camera looking from (+x, +y, +z) toward the origin.
CAM_DIR = normalize([-1.05, -0.82, -2.0])  # camera -> scene
RIGHT = normalize(np.cross(CAM_DIR, [0.0, 1.0, 0.0]))
UP = np.cross(RIGHT, CAM_DIR)
LIGHT_DIR = normalize([-0.25, 0.55, 0.8])

# Ray laser source anchored at the beginning (left edge) of the "hdlopesrocha"
# wordmark, in front of the blob; it fires left into the octree/SDF logo.
RAY_ORIGIN = (338.0, 262.0)
RAY_CAMERA_DEPTH = 4.0  # world units toward the camera: ray direction stays near view vector


def loop_noise(ph: float, seed: float) -> tuple[float, float]:
    """Smooth periodic 2D pseudo-noise in [-1,1] (integer harmonics of ph)."""
    nx = (
        math.sin(2.0 * ph + 0.4 + seed * 1.7) * 0.50
        + math.sin(3.0 * ph + 1.3 + seed * 2.3) * 0.32
        + math.sin(5.0 * ph + 2.1 + seed * 0.9) * 0.18
    )
    ny = (
        math.cos(2.0 * ph + 1.1 + seed * 0.6) * 0.48
        + math.cos(3.0 * ph + 0.2 + seed * 1.9) * 0.34
        + math.sin(7.0 * ph + seed * 1.3) * 0.18
    )
    return nx, ny


def smoothstep_scalar(edge0: float, edge1: float, x: float) -> float:
    t = min(1.0, max(0.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def carve_progress(ph: float) -> float:
    """0 = solid blob, 1 = tunnel fully carved; smooth periodic loop."""
    return smoothstep_scalar(0.06, 0.94, 0.5 - 0.5 * math.cos(ph))


def tunnel_radius(carve: float) -> float:
    return 0.40 * (carve ** 0.82) + 0.006


ORB_SPARK_COUNT = 26


@lru_cache(maxsize=256)
def orb_energy(ph_key: float) -> float:
    """Periodic accumulated energy of the SDF-centre orb as text rays arrive.

    Sums a soft arrival pulse for every text-emitted spark (the same schedule
    used by add_sphere_traced_ray), plus carve/harmonic breathing, so the orb
    swells and brightens as rays flow into it while looping seamlessly.
    """
    ph = float(ph_key)
    carve = carve_progress(ph)
    flow_t = (ph / (2.0 * math.pi)) % 1.0
    accum = 0.0
    for i in range(ORB_SPARK_COUNT):
        speed = 1.0 + float(i % 3)
        phase = i / ORB_SPARK_COUNT + 0.05 * math.sin(ph * 2.0 + i * 1.1)
        uhead = (flow_t * speed + phase) % 1.0
        d = min(uhead, 1.0 - uhead)
        accum += math.exp(-((d / 0.10) ** 2))
    harmonic = 0.5 + 0.5 * math.sin(4.0 * ph + 0.7)
    energy = 0.44 + 0.34 * carve + 0.14 * harmonic + 0.030 * accum
    return float(np.clip(energy, 0.30, 1.35))


def point_segment_distance(points: np.ndarray, a: np.ndarray, b: np.ndarray) -> np.ndarray:
    ab = b - a
    h = np.clip(np.sum((points - a) * ab, axis=-1) / np.dot(ab, ab), 0.0, 1.0)
    return np.linalg.norm(points - (a + h[..., None] * ab), axis=-1)


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b * (1.0 - h) + a * h - k * h * (1.0 - h)


def smax(a, b, k):
    return -smin(-a, -b, k)


def sd_ellipsoid(p, r):
    q = p / r
    k0 = np.linalg.norm(q, axis=-1)
    k1 = np.linalg.norm(q / r, axis=-1)
    return np.where(k1 > 1.0e-6, k0 * (k0 - 1.0) / np.maximum(k1, 1.0e-6), -1.0)


def sdf_blob_base(p, ph):
    """Smooth wobbly smooth-union SDF blob (original-logo organic form)."""
    p = np.asarray(p, dtype=np.float32)
    rad = np.array(
        [
            0.86 + 0.06 * math.sin(ph),
            0.78 + 0.055 * math.sin(2.0 * ph + 0.6),
            0.82 + 0.06 * math.cos(ph),
        ],
        dtype=np.float32,
    )
    d = sd_ellipsoid(p, rad)

    c2 = np.array(
        [-0.42 + 0.09 * math.sin(ph + 0.5), 0.16 + 0.07 * math.cos(ph + 0.2), 0.04 + 0.10 * math.sin(2.0 * ph)],
        dtype=np.float32,
    )
    d = smin(d, np.linalg.norm(p - c2, axis=-1) - (0.46 + 0.045 * math.sin(2.0 * ph + 0.5)), 0.50)

    c3 = np.array(
        [0.20 + 0.08 * math.cos(ph + 0.4), -0.42 + 0.09 * math.sin(ph + 0.9), 0.10 + 0.07 * math.cos(2.0 * ph + 0.3)],
        dtype=np.float32,
    )
    d = smin(d, np.linalg.norm(p - c3, axis=-1) - (0.44 + 0.045 * math.sin(ph + 1.1)), 0.52)

    c4 = np.array(
        [0.34 + 0.06 * math.sin(2.0 * ph + 0.2), 0.36 + 0.06 * math.cos(ph + 0.5), 0.02 + 0.05 * math.sin(ph + 0.8)],
        dtype=np.float32,
    )
    d = smin(d, np.linalg.norm(p - c4, axis=-1) - (0.36 + 0.035 * math.cos(ph + 0.4)), 0.45)
    return d


@lru_cache(maxsize=256)
def ray_state(ph_key: float) -> dict:
    """Noise-cycled laser state for this frame.

    The beam origin stays at the top-right front; its direction cycles with
    smooth periodic noise around the camera view vector. Each frame casts a
    camera-view ray (parallel to CAM_DIR) through a noise-displaced screen
    point, raymarches the visible outer SDF surface and aims the laser at that
    real surface hit. The carved tunnel is aligned with the active laser ray
    from the visible entry lip into the blob, so the hole wanders smoothly
    with the ray direction instead of being fixed.
    """
    ph = float(ph_key)
    nx, ny = loop_noise(ph, 3.7)
    nx2, ny2 = loop_noise(ph, 9.1)
    # Noise-displaced view-ray target in logo pixels: wanders over the visible
    # front surface of the SDF blob.
    px = LOGO_CX + 2.0 + 30.0 * nx + 6.0 * nx2
    py = LOGO_CY - 2.0 + 24.0 * ny + 5.0 * ny2

    sx = (px - LOGO_CX) / LOGO_SCALE
    sy = -(py - LOGO_CY) / LOGO_SCALE
    ro = RIGHT * sx + UP * sy - CAM_DIR * 4.0
    t = 0.0
    hit_world = None
    for _ in range(90):
        p = ro + CAM_DIR * t
        d = float(sdf_blob_base(p[None, :], ph)[0])
        if d < 0.002:
            hit_world = p
            break
        t += max(d * 0.62, 0.004)
        if t > 5.0:
            break
    if hit_world is None:
        # Fallback: centre of the blob.
        sx = (LOGO_CX - LOGO_CX) / LOGO_SCALE
        sy = 0.0
        hit_world = CAM_DIR * 0.8

    origin_screen = (RAY_ORIGIN[0] + 4.0 * nx2, RAY_ORIGIN[1] + 3.0 * ny2)
    ray_origin_world = (
        -CAM_DIR * RAY_CAMERA_DEPTH
        + RIGHT * ((origin_screen[0] - LOGO_CX) / LOGO_SCALE)
        + UP * (-(origin_screen[1] - LOGO_CY) / LOGO_SCALE)
    ).astype(np.float32)
    ray_dir = normalize(hit_world - ray_origin_world)
    hit_sx, hit_sy, _ = project_points(hit_world[None, :])
    carve = carve_progress(ph)
    # Carve along the active laser ray from the visible surface entry inward.
    tunnel_front = (hit_world - ray_dir * 0.60).astype(np.float32)
    tunnel_back = (hit_world + ray_dir * 2.50).astype(np.float32)
    # Point along the active carve ray closest to the SDF blob centre (the
    # accumulating orb focus: text-emitted plasma rays converge here).
    t_center = float(np.clip(-np.dot(hit_world, ray_dir), 0.18, 1.25))
    center_world = (hit_world + ray_dir * t_center).astype(np.float32)
    csx, csy, _ = project_points(center_world[None, :])
    return {
        "origin_screen": origin_screen,
        "hit_screen": (float(hit_sx[0]), float(hit_sy[0])),
        "center_screen": (float(csx[0]), float(csy[0])),
        "hit_world": hit_world.astype(np.float32),
        "center_world": center_world,
        "ray_dir": ray_dir.astype(np.float32),
        "tunnel_front": tunnel_front,
        "tunnel_back": tunnel_back,
        "carve": float(carve),
        "radius": float(tunnel_radius(carve)),
    }


def quad_bezier_xy(sx: float, sy: float, bx: float, by: float, jx: float, jy: float, u: float) -> np.ndarray:
    """Point on the quadratic Bezier path of a wordmark-emitted plasma ray."""
    om = 1.0 - u
    return np.array(
        [
            om * om * sx + 2.0 * om * u * bx + u * u * jx,
            om * om * sy + 2.0 * om * u * by + u * u * jy,
        ],
        dtype=np.float32,
    )


@lru_cache(maxsize=256)
def text_ray_paths(ph_key: float) -> tuple[float, tuple]:
    """Geometry of the wordmark plasma rays and the orb radius for this frame.

    Shared by the ray renderer, the text emission glints and the octree
    illumination pass so all three agree on every ray's curve and intensity.
    """
    ph = float(ph_key)
    state = ray_state(round(ph, 9))
    cx, cy = state["center_screen"]
    energy = orb_energy(round(ph, 9))
    orb_r = max(10.0 + 7.0 * energy + 1.4 * math.sin(ph * 3.0 + 0.4), 8.0)
    flow_t = (ph / (2.0 * math.pi)) % 1.0
    n_sparks = ORB_SPARK_COUNT
    src_xs = np.linspace(348.0, 842.0, n_sparks).astype(np.float32)
    rays = []
    for i in range(n_sparks):
        jx = cx + orb_r * 0.68 * math.cos(i * 2.399963 + ph * 0.9)
        jy = cy + orb_r * 0.68 * math.sin(i * 2.399963 + ph * 0.9)
        sx = float(src_xs[i]) + 6.0 * math.sin(ph * 2.0 + i * 2.1)
        sy = 245.0 + 15.0 * math.sin(i * 1.9 + 0.4) + 5.0 * math.sin(ph * 2.0 + i * 1.3)
        dirx, diry = jx - sx, jy - sy
        plen = max(math.hypot(dirx, diry), 1.0)
        perp_x, perp_y = -diry / plen, dirx / plen
        side = 1.0 if (i % 2 == 0) else -1.0
        bend = side * (24.0 + 14.0 * ((i * 5) % 4) + 10.0 * math.sin(i * 1.7 + ph * 0.65))
        beat_x = 0.5 * (sx + jx) + perp_x * bend
        beat_y = 0.5 * (sy + jy) + perp_y * bend
        speed = 1.0 + float(i % 3)
        uhead = (flow_t * speed + i / n_sparks + 0.05 * math.sin(ph * 2.0 + i * 1.1)) % 1.0
        env = (smoothstep_scalar(0.0, 0.12, uhead) ** 0.50) * (1.0 - smoothstep_scalar(0.78, 0.995, uhead))
        rays.append((sx, sy, beat_x, beat_y, jx, jy, uhead, env))
    return orb_r, tuple(rays)


def octree_ray_light_field(ph: float) -> np.ndarray:
    """Warm illumination on the logo/octree pixel grid from active text rays.

    The field peaks along each active ray trail and falls off in a soft halo,
    so octree cubes and nodes crossed by the rays light up and cool down as
    the rays sweep past.
    """
    _, rays = text_ray_paths(round(float(ph), 9))
    yy, xx = np.mgrid[0:LOGO_H, 0:LOGO_W].astype(np.float32)
    pts = np.stack((xx + 0.5, yy + 0.5), axis=-1)
    field = np.zeros((LOGO_H, LOGO_W), dtype=np.float32)
    for sx, sy, bx, by, jx, jy, uhead, env in rays:
        if env < 0.015:
            continue
        u_tail = max(uhead - 0.33, 0.0)
        n_seg = 4
        for jseg in range(n_seg):
            u0 = u_tail + (uhead - u_tail) * (jseg / n_seg)
            u1 = u_tail + (uhead - u_tail) * ((jseg + 1) / n_seg)
            if u1 - u0 < 1.0e-4:
                continue
            p0 = quad_bezier_xy(sx, sy, bx, by, jx, jy, u0)
            p1 = quad_bezier_xy(sx, sy, bx, by, jx, jy, u1)
            d = point_segment_distance(pts, p0, p1)
            um = 0.5 * (u0 + u1)
            frac = (um - u_tail) / max(uhead - u_tail, 1.0e-4)
            decay = env * (0.12 + 0.88 * frac ** 1.30)
            light = decay * (
                0.95 * np.exp(-((d / 10.5) ** 2))
                + 0.30 * np.exp(-((d / 22.0) ** 2))
            )
            field = np.maximum(field, light)
    return field.astype(np.float32)


def ray_tunnel(ph: float) -> tuple[np.ndarray, np.ndarray]:
    state = ray_state(round(float(ph), 9))
    return state["tunnel_front"], state["tunnel_back"]


def sdf_blob(p, ph):
    """Blob SDF with the laser tunnel carved along the active ray."""
    d = sdf_blob_base(p, ph)
    state = ray_state(round(float(ph), 9))
    carve = state["carve"]
    if carve > 1.0e-4:
        p = np.asarray(p, dtype=np.float32)
        dist = point_segment_distance(p, state["tunnel_front"], state["tunnel_back"])
        dh = dist - state["radius"]
        carved = smax(d, -dh, 0.27)
        d = np.where(carve > 1.0e-4, carved, d)
    return d


def sdf_grad(p, ph, eps=0.012):
    g = np.zeros_like(p)
    for i in range(3):
        e = np.zeros(3, dtype=np.float32)
        e[i] = eps
        g[..., i] = sdf_blob(p + e, ph) - sdf_blob(p - e, ph)
    n = np.linalg.norm(g, axis=-1, keepdims=True)
    return g / np.maximum(n, 1.0e-6)


def project_points(pts):
    """World points -> (screen x, screen y, camera depth) in logo pixels."""
    pts = np.asarray(pts, dtype=np.float32)
    sx = np.sum(pts * RIGHT, axis=-1) * LOGO_SCALE + LOGO_CX
    sy = -np.sum(pts * UP, axis=-1) * LOGO_SCALE + LOGO_CY
    depth = np.sum(pts * CAM_DIR, axis=-1)
    return sx, sy, depth


def hash2(ix, iy, seed=0):
    h = (
        ix.astype(np.uint64) * np.uint64(374761393)
        + iy.astype(np.uint64) * np.uint64(668265263)
        + np.uint64(seed) * np.uint64(1442695041)
    ) & np.uint64(0xFFFFFFFF)
    h = ((h ^ (h >> np.uint64(13))) * np.uint64(1274126177)) & np.uint64(0xFFFFFFFF)
    h = h ^ (h >> np.uint64(16))
    return h.astype(np.float32) / 4294967295.0


def render_blob(ph):
    """Sphere-trace the morphing 3D SDF blob into a logo-sized RGBA layer."""
    yy, xx = np.mgrid[0:LOGO_H, 0:LOGO_W].astype(np.float32)
    sx = (xx + 0.5 - LOGO_CX) / LOGO_SCALE
    sy = -(yy + 0.5 - LOGO_CY) / LOGO_SCALE
    ro = RIGHT[None, None, :] * sx[..., None] + UP[None, None, :] * sy[..., None] - CAM_DIR[None, None, :] * 4.0
    n_pix = LOGO_W * LOGO_H
    ro_flat = ro.reshape(n_pix, 3)
    t = np.zeros(n_pix, dtype=np.float32)
    active = np.ones(n_pix, dtype=bool)
    hit = np.zeros(n_pix, dtype=bool)
    min_d = np.full(n_pix, 1.0e9, dtype=np.float32)
    min_p = np.zeros((n_pix, 3), dtype=np.float32)

    for _ in range(58):
        if not active.any():
            break
        idx = np.where(active)[0]
        p = ro_flat[idx] + CAM_DIR[None, :] * t[idx, None]
        d = sdf_blob(p, ph)
        better = d < min_d[idx]
        if better.any():
            bi = idx[better]
            min_d[bi] = d[better]
            min_p[bi] = p[better]
        hit_now = d < 0.003
        if hit_now.any():
            hi = idx[hit_now]
            hit[hi] = True
            active[hi] = False
        t[idx] += np.where(hit_now, d, np.maximum(d * 0.62, 0.004))
        far = t[idx] > 5.0
        active[idx[far]] = False

    min_d = min_d.reshape(LOGO_H, LOGO_W)
    min_p = min_p.reshape(LOGO_H, LOGO_W, 3)
    hit = hit.reshape(LOGO_H, LOGO_W)
    near = (~hit) & (min_d < 0.017)
    shade_mask = hit | near
    ys, xs = np.where(shade_mask)
    p = min_p[shade_mask]
    n = sdf_grad(p, ph)
    ndl = np.clip(np.sum(n * LIGHT_DIR, axis=1), 0.0, 1.0)
    ndc = np.clip(np.sum(n * (-CAM_DIR), axis=1), 0.0, 1.0)
    halfv = normalize([-0.1, 0.35, 0.93])
    spec = np.clip(np.sum(n * halfv, axis=1), 0.0, 1.0) ** 26

    yn = np.clip(0.50 + 0.55 * p[:, 1] + 0.10 * p[:, 0], 0.0, 1.0)[:, None]
    deep_glass = np.array([0.012, 0.10, 0.36], dtype=np.float32)
    mid_glass = np.array([0.025, 0.36, 0.78], dtype=np.float32)
    hi_glass = np.array([0.10, 0.62, 0.96], dtype=np.float32)
    ice_blue = np.array([0.70, 0.90, 1.0], dtype=np.float32)
    cyan = np.array([0.22, 0.86, 1.0], dtype=np.float32)

    # Blue frosted-glass body: deep translucent blue volume, soft internal
    # glow and blurred subsurface rim.
    col = deep_glass * (1.0 - yn) + mid_glass * yn
    col = col * (0.42 + 0.54 * ndl[:, None]) + hi_glass[None, :] * (0.26 * ndc[:, None] ** 1.4)
    rim = 1.0 - ndc
    col = (
        col
        + np.array([0.16, 0.42, 0.88], dtype=np.float32)[None, :] * (0.50 * rim[:, None] ** 1.7)
        + ice_blue[None, :] * (0.28 * rim[:, None] ** 3.5)
    )

    # Plasma Voronoi texture following the 3D SDF surface (seen inside glass).
    vedge, cell_tone, cell_d = voronoi3_surface(p, ph)
    col = col * (0.86 + 0.22 * cell_tone[:, None])
    cell_pulse = 0.5 + 0.5 * np.sin(cell_d * 17.0 - ph * 2.0 + cell_tone * 6.28318)
    col = col + np.array([0.10, 0.32, 0.80], dtype=np.float32)[None, :] * (0.10 * cell_pulse[:, None])
    vline = np.exp(-((vedge / 0.040) ** 2)) + 0.22 * np.exp(-((vedge / 0.10) ** 2))
    plasma_col = np.array([0.35, 0.80, 1.0], dtype=np.float32) * 0.70 + np.array([0.75, 0.95, 1.0], dtype=np.float32) * 0.30
    col = col + plasma_col[None, :] * (np.clip(vline, 0.0, 1.4)[:, None] * 0.52)

    # Plasma pulsed lines generated from the camera view direction: wavefront
    # sheets along the view vector plus rings expanding from the view axis,
    # evaluated in 3D on the surface so they wrap around the wobbling blob.
    view_depth = np.sum(p * CAM_DIR, axis=1)
    u_view = np.sum(p * RIGHT, axis=1)
    v_view = np.sum(p * UP, axis=1)
    r_view = np.hypot(u_view, v_view)
    wobble = 0.85 * np.sin(p[:, 1] * 8.0 + p[:, 0] * 6.5 + ph * 1.1) + 0.4 * np.sin(cell_d * 8.0 + cell_tone * 6.28318 - ph * 0.7)
    wave_phase = view_depth * 30.0 - ph * 2.0 + wobble + 0.6 * np.sin(r_view * 12.0 + ph)
    bands = np.exp(-((np.sin(wave_phase) / 0.125) ** 2))
    ring_phase = r_view * 27.0 - ph * 2.0 + 0.65 * np.sin(view_depth * 10.0 + ph * 0.8) + 0.35 * np.sin(p[:, 2] * 9.0 - ph)
    rings = np.exp(-((np.sin(ring_phase) / 0.14) ** 2))
    col = (
        col
        + np.array([0.55, 0.88, 1.0], dtype=np.float32)[None, :] * (0.26 * bands[:, None])
        + cyan[None, :] * (0.18 * rings[:, None])
    )

    # Laser-heated tunnel walls / entry lip: inner emissive burst stronger as
    # the hole opens (amber/white plasma light emitted from inside the SDF).
    ray = ray_state(round(float(ph), 9))
    carve = ray["carve"]
    if carve > 1.0e-4:
        d_axis = point_segment_distance(p, ray["tunnel_front"], ray["tunnel_back"])
        hot = np.exp(-((d_axis / (ray["radius"] * 1.15 + 0.035)) ** 2)) * carve
        hot_gain = (0.58 + 0.72 * carve) * (0.82 + 0.18 * math.sin(ph * 4.0))
        col = (
            col
            + AMBER[None, :] * (0.50 * hot_gain * hot[:, None])
            + WARM_WHITE[None, :] * (0.24 * hot_gain * hot[:, None] ** 2)
            + cyan[None, :] * (0.14 * hot_gain * hot[:, None])
        )

    # Glassy blurred reflections: procedural sky/light environment reflected
    # by the surface normal, weighted by Fresnel, plus broad frosted specular.
    dot_dn = np.sum(n * CAM_DIR[None, :], axis=1)
    refl = CAM_DIR[None, :] - 2.0 * dot_dn[:, None] * n
    up_r = refl[:, 1]
    streak = np.exp(-(((up_r - 0.58) / 0.16) ** 2)) * (0.62 + 0.38 * np.sin(refl[:, 0] * 8.0 + ph + 3.0 * refl[:, 2]))
    stripes = 0.5 + 0.5 * np.sin(refl[:, 0] * 9.0 + refl[:, 2] * 7.0 + ph * 0.6)
    env_t = np.clip(0.34 + 0.64 * up_r + 0.18 * (stripes - 0.5), 0.0, 1.0)[:, None]
    env_col = (
        deep_glass[None, :] * (1.0 - env_t)
        + np.array([0.34, 0.70, 1.0], dtype=np.float32)[None, :] * env_t
        + ice_blue[None, :] * (0.46 * streak[:, None])
    )
    fresnel = np.clip(0.06 + 0.94 * rim ** 3.6, 0.0, 1.0)[:, None]
    col = col * (1.0 - 0.52 * fresnel) + env_col * (0.90 * fresnel)
    ndh = np.clip(np.sum(n * halfv[None, :], axis=1), 0.0, 1.0)
    soft_spec = ndh ** 6
    tight_spec = ndh ** 54
    col = col + ice_blue[None, :] * (0.20 * soft_spec[:, None] + 0.62 * tight_spec[:, None])

    alpha = np.ones(len(xs), dtype=np.float32)
    if near.any():
        alpha[near[shade_mask]] = np.clip(1.0 - min_d[near] / 0.017, 0.0, 1.0) ** 0.8
    out = np.zeros((LOGO_H, LOGO_W, 4), dtype=np.float32)
    out[ys, xs, :3] = np.clip(col, 0.0, 1.0)
    out[ys, xs, 3] = alpha
    return out


CUBE_EDGES = [(0, 1), (0, 2), (0, 4), (1, 3), (1, 5), (2, 3), (2, 6), (3, 7), (4, 5), (4, 6), (5, 7), (6, 7)]
CUBE_FACES = ([0, 1, 3, 2], [4, 5, 7, 6], [0, 1, 5, 4], [2, 3, 7, 6], [0, 2, 6, 4], [1, 3, 7, 5])


def collect_octree(ph, root_half=1.34, max_depth=3):
    """Adaptive octree leaves rebuilt from the carved SDF blob; nodes along the
    laser tunnel retract/skip according to the removal amount."""
    cubes = []
    ray = ray_state(round(float(ph), 9))
    carve = ray["carve"]
    hole_r = ray["radius"]

    def add_leaf(center, half, depth, near_surface, cval):
        removal = 0.0
        if carve > 1.0e-4:
            d_axis = float(point_segment_distance(center[None, :], ray["tunnel_front"], ray["tunnel_back"])[0])
            removal = float(np.clip(1.0 - d_axis / (hole_r + half * 0.85), 0.0, 1.0)) * carve
            if removal > 0.86:
                return  # vaporized by the laser along its tunnel
        cubes.append((center, half, depth, near_surface, cval, removal))

    def sub(center, half, depth):
        corners = np.array(
            [[sx, sy, sz] for sx in (-half, half) for sy in (-half, half) for sz in (-half, half)],
            dtype=np.float32,
        ) + center[None, :]
        vals = sdf_blob(corners, ph)
        cval = float(sdf_blob(center[None, :], ph)[0])
        mn, mx = float(vals.min()), float(vals.max())
        near_surface = (mn < 0.07) and (mx > -0.07)
        near_surface = near_surface or abs(cval) < half * 0.75
        if depth == 0:
            for octant in range(8):
                off = np.array(
                    [(-1 if (octant & 1) == 0 else 1), (-1 if (octant & 2) == 0 else 1), (-1 if (octant & 4) == 0 else 1)],
                    dtype=np.float32,
                ) * (half * 0.5)
                sub(center + off, half * 0.5, 1)
            return
        if depth < max_depth and near_surface:
            for octant in range(8):
                off = np.array(
                    [(-1 if (octant & 1) == 0 else 1), (-1 if (octant & 2) == 0 else 1), (-1 if (octant & 4) == 0 else 1)],
                    dtype=np.float32,
                ) * (half * 0.5)
                sub(center + off, half * 0.5, depth + 1)
            return
        if mx < -0.02 * half:
            return  # solid interior: no stored node
        if depth >= 2 or abs(cval) < 1.0:
            add_leaf(center, half, depth, near_surface, cval)

    sub(np.zeros(3, dtype=np.float32), root_half, 0)
    return cubes


def deformed_cube_corners(center, half, ph, removal=0.0):
    # Surface-tracking cubes shrink away from the laser tunnel as it removes
    # material, then deform along the current carved SDF gradient.
    half_eff = half * (1.0 - 0.55 * removal)
    corners = np.array(
        [[sx, sy, sz] for sx in (-half_eff, half_eff) for sy in (-half_eff, half_eff) for sz in (-half_eff, half_eff)],
        dtype=np.float32,
    ) + center[None, :]
    vals = sdf_blob(corners, ph)
    grad = sdf_grad(corners, ph)
    amt = np.clip(vals, -0.22 * half_eff, 0.22 * half_eff) * 0.42
    breathe = 1.0 + 0.30 * np.sin(ph * 2.0 + vals * 4.0)
    return corners - grad * (amt * breathe)[:, None]


def mix_color(c1, c2, t):
    t = min(1.0, max(0.0, t))
    return tuple(int(round(c1[i] * (1.0 - t) + c2[i] * t)) for i in range(3))


def draw_octree(cubes, ph, supersample=2, ray_light=None):
    """Render the adaptive octree wireframe with key-friendly opaque-ish inks.

    ``ray_light`` is the per-pixel wordmark-ray illumination field: cube
    vertices crossed by active rays get warm glowing node glints.
    """
    s = supersample
    img = Image.new("RGBA", (LOGO_W * s, LOGO_H * s), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img, "RGBA")
    ordered = []
    for center, half, depth, near, cval, removal in cubes:
        _, _, dep = project_points(center[None, :])
        ordered.append((float(dep[0]), center, half, depth, near, cval, removal))
    ordered.sort(key=lambda item: -item[0])

    hot_edge = (255, 190, 96)
    for dep, center, half, depth, near, cval, removal in ordered:
        corners = deformed_cube_corners(center, half, ph, removal)
        sx, sy, _ = project_points(corners)
        pts = [(float(sx[i]) * s, float(sy[i]) * s) for i in range(8)]
        if ray_light is not None:
            xi = np.clip(np.round(sx).astype(np.int32), 0, LOGO_W - 1)
            yi = np.clip(np.round(sy).astype(np.int32), 0, LOGO_H - 1)
            corner_light = ray_light[yi, xi]
        else:
            corner_light = np.zeros(8, dtype=np.float32)
        heat = min(1.0, removal * 0.85)
        if near:
            face = mix_color((14, 72, 150), (170, 88, 34), heat)
            for f in CUBE_FACES[1:]:
                draw.polygon([pts[i] for i in f], fill=(face[0], face[1], face[2], 74))
            edge = mix_color((105, 236, 255), hot_edge, heat)
            width = 2 if depth <= 3 else 1
            for a, b in CUBE_EDGES:
                draw.line([pts[a], pts[b]], fill=(edge[0], edge[1], edge[2], 236), width=width)
        else:
            face = mix_color((12, 52, 128), (150, 78, 38), heat)
            for f in CUBE_FACES[:3]:
                draw.polygon([pts[i] for i in f], fill=(face[0], face[1], face[2], 92))
            edge = mix_color((54, 154, 232), hot_edge, heat)
            alpha = 196 if depth <= 2 else 148
            width = 2 if depth <= 1 else 1
            for a, b in CUBE_EDGES:
                draw.line([pts[a], pts[b]], fill=(edge[0], edge[1], edge[2], alpha), width=width)
        # Nodes hit by wordmark rays light up with a warm halo and white-hot pin.
        for idx in range(8):
            lit = float(corner_light[idx])
            if lit <= 0.16:
                continue
            lit = min(lit, 1.35)
            nx_, ny_ = pts[idx]
            halo_r = (1.8 + 2.6 * lit) * s
            draw.ellipse(
                [nx_ - halo_r, ny_ - halo_r, nx_ + halo_r, ny_ + halo_r],
                fill=(255, 176, 78, int(min(0.62 * lit, 0.86) * 255)),
            )
            core_r = max(0.9, (0.75 + 0.95 * lit) * s)
            draw.ellipse(
                [nx_ - core_r, ny_ - core_r, nx_ + core_r, ny_ + core_r],
                fill=(255, 240, 208, int(min(0.62 + 0.38 * lit, 0.98) * 255)),
            )
    return np.asarray(img.resize((LOGO_W, LOGO_H), Image.Resampling.LANCZOS)).astype(np.float32) / 255.0


def blob_ray_hit_screen(ph):
    """Visible-surface hit point of the noise-cycled laser for this frame."""
    return ray_state(round(float(ph), 9))["hit_screen"]


def render_logo_scene(ph):
    """Return the composited 3D logo+octree RGBA layer (LOGO_W x LOGO_H)."""
    blob = render_blob(ph)
    cubes = collect_octree(ph)
    ray_light = octree_ray_light_field(ph)
    octree = draw_octree(cubes, ph, ray_light=ray_light)
    # Warm-lit octree pixels where active wordmark rays cross the cubes/nodes.
    octree_alpha = octree[..., 3:4]
    octree_lit = np.clip(ray_light, 0.0, 1.8)[..., None] * octree_alpha
    hot_tint = WARM_WHITE * 0.64 + AMBER * 0.36
    octree[..., :3] = np.clip(
        octree[..., :3] * (1.0 + 1.05 * octree_lit)
        + hot_tint[None, None, :] * (0.82 * octree_lit),
        0.0,
        1.0,
    )
    octree[..., 3:4] = np.clip(octree_alpha + 0.30 * octree_lit, 0.0, 1.0)

    yy, xx = np.mgrid[0:LOGO_H, 0:LOGO_W].astype(np.float32)
    r = np.hypot(xx + 0.5 - LOGO_CX, yy + 0.5 - LOGO_CY)
    # Pulsing aura behind the logo.
    pulse = 0.5 + 0.5 * math.sin(2.0 * ph)
    aura_a = np.exp(-((r / (118.0 + 8.0 * pulse)) ** 4)) * (0.42 + 0.10 * pulse)
    base = np.zeros((LOGO_H, LOGO_W, 4), dtype=np.float32)
    base[..., :3] = CYAN
    base[..., 3] = aura_a.astype(np.float32)

    def over_layer(dst, src):
        sa = src[..., 3:4]
        da = dst[..., 3:4]
        out_a = sa + da * (1.0 - sa)
        prem = src[..., :3] * sa + dst[..., :3] * (da * (1.0 - sa))
        rgb = np.where(out_a > 1.0e-6, prem / np.maximum(out_a, 1.0e-6), 0.0)
        return np.dstack([rgb, out_a]).astype(np.float32)

    base = over_layer(base, blob)
    base = over_layer(base, octree)

    # Emissive lens flare emitted from inside the SDF tunnel where the laser
    # carved the hole: an inner light core, warm bloom, anamorphic streaks,
    # prismatic halo rings, star needles and lens ghosts along the optic axis.
    flare_state = ray_state(round(float(ph), 9))
    flare_carve = flare_state["carve"]
    ftx, fty = flare_state["hit_screen"]
    fox, foy = flare_state["origin_screen"]
    fdx, fdy = ftx - fox, fty - foy
    flen = max(math.hypot(fdx, fdy), 1.0e-3)
    fdx /= flen
    fdy /= flen
    # Lens flare sits at the SDF-centre focus point inside the carved tunnel.
    fx, fy = flare_state["center_screen"]
    FX = xx + 0.5
    FY = yy + 0.5
    dxf = FX - fx
    dyf = FY - fy
    rf = np.hypot(dxf, dyf)
    flare_energy = 0.28 + 0.92 * orb_energy(round(float(ph), 9))
    flare = np.zeros_like(base)

    def add_flare(color, alpha):
        nonlocal flare
        layer = np.zeros_like(base)
        layer[..., :3] = color
        layer[..., 3] = np.clip(alpha, 0.0, 1.0).astype(np.float32)
        flare = over_layer(flare, layer)

    # Soft chromatic halo rings around the inner emissive point.
    halo1 = np.exp(-((rf - (15.0 + 11.0 * flare_carve)) / 1.9) ** 2)
    halo2 = np.exp(-((rf - (28.0 + 17.0 * flare_carve)) / 2.8) ** 2)
    add_flare(np.array([0.42, 0.80, 1.00], dtype=np.float32), halo1 * (0.42 * flare_energy))
    add_flare(np.array([0.64, 0.52, 1.00], dtype=np.float32), halo2 * (0.32 * flare_energy))

    # Ghost reflections along the flare-centre -> optic-centre axis.
    axis_x = fx - LOGO_CX
    axis_y = fy - LOGO_CY
    for k, rad, col in (
        (0.55, 9.0, np.array([0.38, 0.76, 1.00], dtype=np.float32)),
        (0.95, 14.5, np.array([0.78, 0.52, 1.00], dtype=np.float32)),
        (1.42, 6.5, np.array([1.00, 0.72, 0.34], dtype=np.float32)),
    ):
        gx = LOGO_CX - k * axis_x
        gy = LOGO_CY - k * axis_y
        rg = np.hypot(FX - gx, FY - gy)
        ghost = np.exp(-((rg / rad) ** 4)) * 0.22 + np.exp(-((rg - rad) / 1.5) ** 2) * 0.25
        add_flare(col, ghost * flare_energy)

    # Anamorphic lens streaks crossing the hole (slightly rotated).
    ca, sa = math.cos(0.09), math.sin(0.09)
    su = dxf * ca + dyf * sa
    sv = -dxf * sa + dyf * ca
    streak_h = np.exp(-(np.abs(su) / (58.0 * (0.62 + 0.58 * flare_carve))) ** 1.5) * np.exp(-((sv / 1.7) ** 2))
    streak_v = np.exp(-(np.abs(sv) / (30.0 * (0.55 + 0.45 * flare_carve))) ** 1.6) * np.exp(-((su / 1.5) ** 2))
    add_flare(np.array([1.00, 0.86, 0.58], dtype=np.float32), streak_h * (0.56 * flare_energy))
    add_flare(np.array([0.72, 0.90, 1.00], dtype=np.float32), streak_v * (0.30 * flare_energy))

    # Star needles and warm/white inner bloom from inside the SDF.
    theta_f = np.arctan2(dyf, dxf)
    star = np.zeros_like(rf)
    for k in range(6):
        ang = k * math.pi / 3.0 + 0.22 * ph + 0.3 * math.sin(k * 1.7)
        dth = np.arctan2(np.sin(theta_f - ang), np.cos(theta_f - ang))
        star += np.exp(-((dth / (0.026 + 0.016 * flare_carve)) ** 2))
    star_r = np.exp(-((rf / (22.0 * (0.50 + 0.55 * flare_carve))) ** 1.35)) * (rf > 1.2)
    add_flare(np.array([0.90, 0.98, 1.00], dtype=np.float32), star * star_r * (0.42 * flare_energy))
    bloom_inner = np.exp(-((rf / (27.0 + 16.0 * flare_carve)) ** 2)) * 0.34
    add_flare(np.array([1.00, 0.68, 0.30], dtype=np.float32), bloom_inner * (0.58 + 0.42 * flare_carve) * (0.75 + 0.25 * math.sin(ph * 4.0)))
    core_inner = np.exp(-((rf / (6.2 + 3.2 * flare_carve)) ** 2))
    add_flare(np.array([1.00, 0.95, 0.82], dtype=np.float32), core_inner * (0.55 + 0.45 * flare_carve))
    base = over_layer(base, flare)

    # Expanding SDF-like iso-contour rings around the octree cluster.
    cx, cy = LOGO_CX, LOGO_CY
    theta = np.arctan2(yy + 0.5 - cy, xx + 0.5 - cx)
    rr = np.hypot(xx + 0.5 - cx, yy + 0.5 - cy)
    rings_rgb = np.zeros_like(base)
    for i in range(3):
        u = (ph / (2.0 * math.pi) + i / 3.0) % 1.0
        radius = 132.0 + 44.0 * u + 5.0 * np.sin(3.0 * theta + ph + i * 2.1)
        band = np.exp(-((rr - radius) / 1.8) ** 2) * (1.0 - u) ** 1.5 * 0.78
        ring_color = (CYAN * (1.0 - u) + TEAL * u).astype(np.float32)
        ring = np.zeros_like(base)
        ring[..., :3] = ring_color
        ring[..., 3] = np.clip(band, 0.0, 1.0)
        rings_rgb = over_layer(rings_rgb, ring)
    return over_layer(base, rings_rgb)


# ---------------------------------------------------------------------------
# Generic float RGBA canvas
# ---------------------------------------------------------------------------
class Canvas:
    def __init__(self, width: int, height: int):
        self.w = width
        self.h = height
        self.rgb = np.zeros((height, width, 3), dtype=np.float32)
        self.a = np.zeros((height, width), dtype=np.float32)

    def over(self, color, alpha):
        sa = np.clip(alpha, 0.0, 1.0).astype(np.float32)
        out_a = sa + self.a * (1.0 - sa)
        prem = color * sa[..., None] + self.rgb * (self.a * (1.0 - sa))[..., None]
        valid = out_a > 1.0e-6
        self.rgb = np.where(valid[..., None], prem / np.maximum(out_a[..., None], 1.0e-6), 0.0)
        self.a = out_a

    def over_image(self, rgba: np.ndarray, x0: int, y0: int):
        ph, pw = rgba.shape[:2]
        x1, y1 = x0 + pw, y0 + ph
        sx0, sy0 = max(0, -x0), max(0, -y0)
        dx0, dy0 = max(0, x0), max(0, y0)
        dx1, dy1 = min(self.w, x1), min(self.h, y1)
        if dx1 <= dx0 or dy1 <= dy0:
            return
        patch = rgba[sy0:sy0 + (dy1 - dy0), sx0:sx0 + (dx1 - dx0)]
        src_rgb, src_a = patch[..., :3], patch[..., 3]
        dst_rgb = self.rgb[dy0:dy1, dx0:dx1]
        dst_a = self.a[dy0:dy1, dx0:dx1]
        out_a = src_a + dst_a * (1.0 - src_a)
        prem = src_rgb * src_a[..., None] + dst_rgb * (dst_a * (1.0 - src_a))[..., None]
        valid = out_a > 1.0e-6
        self.rgb[dy0:dy1, dx0:dx1] = np.where(
            valid[..., None], prem / np.maximum(out_a[..., None], 1.0e-6), 0.0
        )
        self.a[dy0:dy1, dx0:dx1] = out_a


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# ---------------------------------------------------------------------------
# 2D SDF text helpers
# ---------------------------------------------------------------------------
def edt_1d(f: np.ndarray) -> np.ndarray:
    n = f.shape[0]
    v = np.zeros(n, dtype=np.int32)
    z = np.zeros(n + 1, dtype=np.float64)
    k = 0
    v[0] = 0
    z[0] = -np.inf
    z[1] = np.inf
    for q in range(1, n):
        fq = f[q] + q * q
        while True:
            p = v[k]
            s = (fq - (f[p] + p * p)) / (2.0 * (q - p))
            if s <= z[k]:
                k -= 1
                if k < 0:
                    k = 0
                    break
            else:
                break
        k += 1
        v[k] = q
        z[k] = s
        z[k + 1] = np.inf
    out = np.empty(n, dtype=np.float64)
    k = 0
    for q in range(n):
        while z[k + 1] < q:
            k += 1
        p = v[k]
        out[q] = (q - p) * (q - p) + f[p]
    return out


def edt_2d(feature: np.ndarray) -> np.ndarray:
    inf = 1.0e12
    f = np.where(feature, 0.0, inf).astype(np.float64)
    for x in range(f.shape[1]):
        f[:, x] = edt_1d(f[:, x])
    for y in range(f.shape[0]):
        f[y, :] = edt_1d(f[y, :])
    return f


def signed_distance(mask: np.ndarray) -> np.ndarray:
    outside = np.sqrt(edt_2d(mask))
    inside = np.sqrt(edt_2d(~mask))
    return (outside - inside).astype(np.float32)


def make_text_sdf(text: str, font_path: Path, size: int, stroke_width: int, box):
    """Rasterize bold text inside a local box and return its signed distance."""
    x0, y0, w, h = box
    font = ImageFont.truetype(str(font_path), size)
    probe = ImageDraw.Draw(Image.new("L", (4, 4)))
    bbox = probe.textbbox((0, 0), text, font=font, stroke_width=stroke_width)
    return font, bbox


def raster_text_sdf(text: str, font: ImageFont.FreeTypeFont, stroke_width: int,
                    box, visual_x: int, visual_y: int) -> np.ndarray:
    """Place the visual top-left of `text` at (visual_x, visual_y) in ROI coords."""
    x0, y0, w, h = box
    probe = ImageDraw.Draw(Image.new("L", (4, 4)))
    bbox = probe.textbbox((0, 0), text, font=font, stroke_width=stroke_width)
    ox = visual_x - x0 - bbox[0]
    oy = visual_y - y0 - bbox[1]
    img = Image.new("L", (w, h), 0)
    ImageDraw.Draw(img).text((ox, oy), text, font=font, fill=255, stroke_width=stroke_width, stroke_fill=255)
    img.save("logs/branding-banner/_last_mask_debug.png") if False else None
    return signed_distance(np.asarray(img) > 127)


def sample_bilinear(arr: np.ndarray, x: np.ndarray, y: np.ndarray) -> np.ndarray:
    h, w = arr.shape
    x0 = np.floor(x).astype(np.int32)
    y0 = np.floor(y).astype(np.int32)
    fx = (x - x0).astype(np.float32)
    fy = (y - y0).astype(np.float32)
    x0c = np.clip(x0, 0, w - 1)
    x1c = np.clip(x0 + 1, 0, w - 1)
    y0c = np.clip(y0, 0, h - 1)
    y1c = np.clip(y0 + 1, 0, h - 1)
    top = arr[y0c, x0c] * (1.0 - fx) + arr[y0c, x1c] * fx
    bot = arr[y1c, x0c] * (1.0 - fx) + arr[y1c, x1c] * fx
    return (top * (1.0 - fy) + bot * fy).astype(np.float32)


def shift2d(arr: np.ndarray, ox: int, oy: int) -> np.ndarray:
    """Shift a 2D array right/down by integer pixels, filling with zeros."""
    out = np.zeros_like(arr)
    h, w = arr.shape
    if abs(ox) >= w or abs(oy) >= h:
        return out
    xs0, xs1 = max(0, -ox), min(w, w - ox)
    ys0, ys1 = max(0, -oy), min(h, h - oy)
    out[ys0 + oy:ys1 + oy, xs0 + ox:xs1 + ox] = arr[ys0:ys1, xs0:xs1]
    return out


def hash3(ix: np.ndarray, iy: np.ndarray, iz: np.ndarray, seed: int) -> np.ndarray:
    h = (
        ix.astype(np.uint64) * np.uint64(374761393)
        + iy.astype(np.uint64) * np.uint64(668265263)
        + iz.astype(np.uint64) * np.uint64(2246822519)
        + np.uint64(seed) * np.uint64(1442695041)
    ) & np.uint64(0xFFFFFFFF)
    h = ((h ^ (h >> np.uint64(13))) * np.uint64(1274126177)) & np.uint64(0xFFFFFFFF)
    h = h ^ (h >> np.uint64(16))
    return h.astype(np.float32) / 4294967295.0


def voronoi3_surface(p: np.ndarray, ph: float):
    """Surface-following 3D plasma Voronoi (F2-F1 border distance, cell tone).

    Evaluated directly on the 3D SDF surface with a periodic plasma domain
    warp, so the cells wrap, stretch and flow with the blob and its wobble.
    """
    px = p[:, 0] * 2.55 + 0.18 * np.sin(p[:, 1] * 6.2 + p[:, 2] * 4.1 + ph * 1.25) + 0.08 * np.sin(p[:, 2] * 11.0 - ph * 0.8)
    py = p[:, 1] * 2.55 + 0.18 * np.sin(p[:, 2] * 5.8 - ph * 0.95 + 1.2) + 0.08 * np.sin(p[:, 0] * 10.5 + ph * 1.1)
    pz = p[:, 2] * 2.55 + 0.18 * np.sin(p[:, 0] * 6.5 + ph * 1.05 + 0.4) + 0.08 * np.sin(p[:, 1] * 10.0 - ph * 0.7)
    q = np.stack([px, py, pz], axis=1).astype(np.float32)
    base = np.floor(q).astype(np.int64)
    frac = q - base
    n = q.shape[0]
    d1 = np.full(n, 1.0e9, dtype=np.float32)
    d2 = d1.copy()
    tone = np.zeros(n, dtype=np.float32)
    fx = frac[:, 0]
    fy = frac[:, 1]
    fz = frac[:, 2]
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                cx = base[:, 0] + dx
                cy = base[:, 1] + dy
                cz = base[:, 2] + dz
                jx = hash3(cx, cy, cz, 7)
                jy = hash3(cx, cy, cz, 23)
                jz = hash3(cx, cy, cz, 41)
                ddx = fx - (dx + jx)
                ddy = fy - (dy + jy)
                ddz = fz - (dz + jz)
                d = np.sqrt(ddx * ddx + ddy * ddy + ddz * ddz)
                m = d < d1
                d2 = np.where(m, d1, np.minimum(d2, d))
                tone = np.where(m, hash3(cx, cy, cz, 67), tone)
                d1 = np.where(m, d, d1)
    return (d2 - d1).astype(np.float32), tone.astype(np.float32), d1.astype(np.float32)


def value_noise3(x: np.ndarray, y: np.ndarray, z: np.ndarray, seed: int) -> np.ndarray:
    xi = np.floor(x).astype(np.int64)
    yi = np.floor(y).astype(np.int64)
    zi = np.floor(z).astype(np.int64)
    xf = (x - xi).astype(np.float32)
    yf = (y - yi).astype(np.float32)
    zf = (z - zi).astype(np.float32)
    u = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0)
    v = yf * yf * yf * (yf * (yf * 6.0 - 15.0) + 10.0)
    w = zf * zf * zf * (zf * (zf * 6.0 - 15.0) + 10.0)
    c000 = hash3(xi, yi, zi, seed)
    c100 = hash3(xi + 1, yi, zi, seed)
    c010 = hash3(xi, yi + 1, zi, seed)
    c110 = hash3(xi + 1, yi + 1, zi, seed)
    c001 = hash3(xi, yi, zi + 1, seed)
    c101 = hash3(xi + 1, yi, zi + 1, seed)
    c011 = hash3(xi, yi + 1, zi + 1, seed)
    c111 = hash3(xi + 1, yi + 1, zi + 1, seed)
    x00 = c000 * (1.0 - u) + c100 * u
    x10 = c010 * (1.0 - u) + c110 * u
    x01 = c001 * (1.0 - u) + c101 * u
    x11 = c011 * (1.0 - u) + c111 * u
    y0 = x00 * (1.0 - v) + x10 * v
    y1 = x01 * (1.0 - v) + x11 * v
    return (y0 * (1.0 - w) + y1 * w).astype(np.float32)


def fbm3(x: np.ndarray, y: np.ndarray, z: np.ndarray, seed: int, octaves: int = 3) -> np.ndarray:
    total = np.zeros_like(x, dtype=np.float32)
    amp = 1.0
    norm = 0.0
    freq = 1.0
    for o in range(octaves):
        total += amp * value_noise3(
            x * freq + 17.3 * o, y * freq - 9.7 * o, z * freq + 5.1 * o, seed + 101 * o
        )
        norm += amp
        amp *= 0.5
        freq *= 2.03
    return total / norm


def lightning_field(x: np.ndarray, y: np.ndarray, z: np.ndarray, ph: float) -> tuple[np.ndarray, np.ndarray]:
    """Domain-warped 3D electric bolts (volumetric lightning density)."""
    wx = x + 13.0 * np.sin(y * 0.034 + z * 0.050 + ph * 0.95)
    wy = y + 13.0 * np.sin(x * 0.030 - z * 0.044 + ph * 0.75 + 1.7)
    wz = z + 10.0 * np.sin(x * 0.028 + y * 0.040 - ph * 1.10 + 0.6)
    n1 = fbm3(wx * 0.019, wy * 0.027, wz * 0.070 + ph * 0.20, 11, 2)
    n2 = value_noise3(wx * 0.050 + 9.0, wy * 0.062 - 4.0, wz * 0.10 + ph * 0.28, 53)
    n3 = value_noise3(wx * 0.040 + 21.0, wy * 0.050 + 2.0, wz * 0.085 - ph * 0.36, 29)
    fil1 = np.exp(-((np.abs(n1 - 0.5) / 0.0045) ** 2))
    fil2 = np.exp(-((np.abs(n3 - 0.5) / 0.0060) ** 2))
    crackle = np.clip((n2 - 0.40) * 3.2, 0.0, 1.0)
    density = np.clip((fil1 * 1.0 + fil2 * 0.40) * (0.18 + 0.82 * crackle), 0.0, 1.3)
    return density.astype(np.float32), n2.astype(np.float32)


def text_3d_distance(sdf2d: np.ndarray, x: np.ndarray, y: np.ndarray, z: np.ndarray,
                     half_depth: float, round_radius: float) -> np.ndarray:
    """Smooth rounded-extrusion 3D SDF from the 2D glyph SDF (pixel units)."""
    s2 = sample_bilinear(sdf2d, x - 0.5, y - 0.5)
    qx = s2 + round_radius
    qy = np.abs(z) - (half_depth - round_radius)
    return (
        np.minimum(np.maximum(qx, qy), 0.0)
        + np.hypot(np.maximum(qx, 0.0), np.maximum(qy, 0.0))
        - round_radius
    ).astype(np.float32)


def sample_sdf3d(sdf2d: np.ndarray, x: np.ndarray, y: np.ndarray, z: np.ndarray,
                 cfg) -> np.ndarray:
    return text_3d_distance(sdf2d, x, y, z, cfg["depth"], cfg["round_radius"])


def raymarch_text_3d(sdf2d: np.ndarray, cfg, ph: float, x0: int, y0: int):
    """Sphere-trace the rounded 3D SDF glyphs with a real procedural material.

    The text is a smoothed 3D SDF (2D glyph distance + rounded extrusion),
    shaded with 3D normals, a flowing 3D procedural cyan/teal material and
    raymarched volumetric lightning: filament density is integrated at several
    depths inside the glyph volume along the view ray and emitted on top.
    Returns (rgb HxWx3, alpha HxW, emission_bloom HxW).
    """
    h, w = sdf2d.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    lx_flat = (xx + 0.5).ravel()
    ly_flat = (yy + 0.5).ravel()
    n_pix = h * w

    depth = float(cfg["depth"])
    radius = float(cfg["round_radius"])
    dx_skew = float(cfg.get("ray_skew_x", -0.26))
    dy_skew = float(cfg.get("ray_skew_y", 0.18))

    # Coarse candidate mask: pixels near the (inflated) 2D glyph SDF.
    sdf_at_pixel = sample_bilinear(sdf2d, lx_flat - 0.5, ly_flat - 0.5)
    candidate = sdf_at_pixel < (radius + depth * 0.42 + 9.0)
    active = candidate.copy()
    z_start = depth + radius + 7.0
    u = np.full(n_pix, -z_start, dtype=np.float32)
    u_end = depth + radius + 7.0
    best_d = np.full(n_pix, 1.0e9, dtype=np.float32)
    best_u = np.zeros(n_pix, dtype=np.float32)
    hit = np.zeros(n_pix, dtype=bool)

    for _ in range(86):
        idx = np.where(active)[0]
        if idx.size == 0:
            break
        uu = u[idx]
        p_x = lx_flat[idx] + dx_skew * uu
        p_y = ly_flat[idx] + dy_skew * uu
        p_z = -uu
        d = sample_sdf3d(sdf2d, p_x, p_y, p_z, cfg)
        better = d < best_d[idx]
        if better.any():
            bi = idx[better]
            best_d[bi] = d[better]
            best_u[bi] = uu[better]
        hit_now = d < 0.10
        if hit_now.any():
            hi = idx[hit_now]
            hit[hi] = True
            active[hi] = False
        step = np.where(hit_now, d, np.maximum(d * 0.62, 0.26))
        u[idx] += step
        outside_end = u[idx] > u_end
        active[idx[outside_end]] = False

    near = (~hit) & (best_d < 0.60)
    shade_mask = hit | near
    idx = np.where(shade_mask)[0]
    rgb = np.zeros((n_pix, 3), dtype=np.float32)
    alpha = np.zeros(n_pix, dtype=np.float32)
    emission_map = np.zeros(n_pix, dtype=np.float32)
    if idx.size > 0:
        uu = best_u[idx]
        p_x = lx_flat[idx] + dx_skew * uu
        p_y = ly_flat[idx] + dy_skew * uu
        p_z = -uu
        # Normals from the 3D SDF gradient.
        eps = 0.85
        gx3 = sample_sdf3d(sdf2d, p_x + eps, p_y, p_z, cfg) - sample_sdf3d(sdf2d, p_x - eps, p_y, p_z, cfg)
        gy3 = sample_sdf3d(sdf2d, p_x, p_y + eps, p_z, cfg) - sample_sdf3d(sdf2d, p_x, p_y - eps, p_z, cfg)
        gz3 = sample_sdf3d(sdf2d, p_x, p_y, p_z + eps, cfg) - sample_sdf3d(sdf2d, p_x, p_y, p_z - eps, cfg)
        glen = np.maximum(np.sqrt(gx3 * gx3 + gy3 * gy3 + gz3 * gz3), 1.0e-5)
        nx3, ny3, nz3 = gx3 / glen, gy3 / glen, gz3 / glen

        gx = p_x + x0
        gy = p_y + y0
        gz = p_z

        # Procedural volumetric material: flowing 3D fBm + strata/cell bands.
        n_a = fbm3(gx * 0.042 + 2.0 * np.sin(ph + gy * 0.02), gy * 0.050, gz * 0.095 + ph * 0.30, 7, 3)
        n_b = fbm3(gx * 0.105 - 3.7, gy * 0.13 + 1.9, gz * 0.22 - ph * 0.45, 19, 2)
        # Rich deep-teal procedural body: flowing 3D fBm tone + strata veins.
        y_norm = np.clip((gy - cfg["visual_y"]) / cfg["visual_h"], 0.0, 1.0)
        v = np.clip(0.64 * (1.0 - y_norm) + 0.34 * (n_a - 0.5) + 0.16 * (n_b - 0.5), 0.0, 1.0)
        mat_deep = np.array([0.02, 0.36, 0.56], dtype=np.float32)
        mat_teal = np.array([0.06, 0.70, 0.86], dtype=np.float32)
        mat_cyan = np.array([0.42, 0.98, 1.00], dtype=np.float32)
        base = mat_deep[None, :] * (1.0 - v[:, None]) + mat_teal[None, :] * v[:, None]
        base = base + mat_cyan[None, :] * (np.clip(v - 0.64, 0.0, 1.0) * 1.4)[:, None]
        strata = np.exp(-((np.sin(gy * 0.16 + gz * 0.12 + n_a * 6.0 - ph * 0.9) / 0.28) ** 2))
        cells = np.abs(fbm3(gx * 0.16, gy * 0.17, gz * 0.30 + ph * 0.2, 31, 2) - 0.5) * 2.0
        cell_lines = np.exp(-((cells / 0.085) ** 2))
        base = base + CYAN[None, :] * (0.10 * cell_lines[:, None]) + ICE[None, :] * (0.06 * strata[:, None])

        # Lighting (top-left-front key + camera fill + Fresnel rim + specular).
        light = normalize([-0.42, -0.55, 0.72])
        ndl = np.clip(nx3 * light[0] + ny3 * light[1] + nz3 * light[2], 0.0, 1.0)
        ndc = np.clip(nz3, 0.0, 1.0)
        half = normalize([light[0], light[1], light[2] + 1.0])
        spec = np.clip(nx3 * half[0] + ny3 * half[1] + nz3 * half[2], 0.0, 1.0) ** 34
        rim = (1.0 - ndc) ** 2.4
        col = base * (0.42 + 0.72 * ndl[:, None]) + ICE[None, :] * (0.52 * spec[:, None]) + CYAN[None, :] * (0.34 * rim[:, None])
        col = col * float(cfg.get("body_gain", 1.0)) + CYAN[None, :] * float(cfg.get("inner_glow", 0.0)) + ICE[None, :] * (0.35 * float(cfg.get("inner_glow", 0.0)))

        # Volumetric lightning: surface filament + integrated interior samples.
        inward = normalize([dx_skew, dy_skew, -1.0])
        bolt_surface, bolt_tint = lightning_field(gx, gy, gz, ph)
        emission = bolt_surface * 1.00
        for depth_px, weight in ((4.0, 0.92), (9.0, 0.62)):
            qx = p_x + inward[0] * depth_px
            qy = p_y + inward[1] * depth_px
            qz = p_z + inward[2] * depth_px
            sd_in = sample_sdf3d(sdf2d, qx, qy, qz, cfg)
            inside = np.clip(0.5 - sd_in / 2.2, 0.0, 1.0)
            dens, _ = lightning_field(qx + x0, qy + y0, qz, ph + 0.13 * depth_px)
            emission += dens * weight * math.exp(-0.055 * depth_px) * inside
        emission = np.clip(emission, 0.0, 1.45)
        bolt_rgb = ICE[None, :] * 0.64 + CYAN[None, :] * 0.18 + AMBER[None, :] * (0.14 + 0.18 * bolt_tint[:, None])
        col = col + bolt_rgb * (emission[:, None] * 1.35)

        a_vals = np.ones(idx.size, dtype=np.float32)
        near_local = near[idx]
        if near_local.any():
            a_vals[near_local] = np.clip(1.0 - best_d[idx][near_local] / 0.60, 0.0, 1.0) ** 0.8
        rgb[idx] = np.clip(col, 0.0, 1.0)
        alpha[idx] = a_vals
        emission_map[idx] = np.clip(emission, 0.0, 1.5) * a_vals

    rgb_img = rgb.reshape(h, w, 3)
    alpha_img = alpha.reshape(h, w)
    em_img = emission_map.reshape(h, w)
    # Soft screen-space bloom around the volumetric lightning filaments.
    em_small = Image.fromarray(np.clip(em_img / 1.5 * 255.0, 0, 255).astype(np.uint8), "L")
    bloom = np.asarray(em_small.filter(ImageFilter.GaussianBlur(3.8))).astype(np.float32) / 255.0 * 1.5
    return rgb_img, alpha_img, bloom.astype(np.float32)


TEXT_BIG_BOX = (312, 160, 616, 224)   # x, y, w, h in ROI coordinates (multiples of cube cell)
TEXT_SMALL_BOX = (312, 122, 384, 112)

TEXT_BIG = dict(
    text="hdlopesrocha",
    font_path=FONT_BOLD,
    size=76,
    stroke=0,
    box=TEXT_BIG_BOX,
    visual_x=345,
    visual_y=228,
    visual_w=523,
    visual_h=66,
    wave_amp=4.4,
    wave_wl=330.0,
    wave_x_amp=2.2,
    bulge_amp=5.6,
    bulge_sigma=46.0,
    depth=13.0,
    round_radius=5.5,
    ray_skew_x=-0.32,
    ray_skew_y=0.22,
    ring_wl=13.5,
    ring_alpha=0.88,
    ring_falloff=44.0,
    glow_near=11.0,
    glow_far=30.0,
    glow_a1=0.66,
    glow_a2=0.30,
    top_color=np.array([0.38, 0.98, 1.00], dtype=np.float32),
    bottom_color=np.array([0.04, 0.58, 0.74], dtype=np.float32),
    side_back=np.array([0.012, 0.10, 0.20], dtype=np.float32),
    side_front=np.array([0.03, 0.44, 0.62], dtype=np.float32),
    rim_strength=0.85,
    sheen_strength=0.36,
    body_gain=1.04,
    inner_glow=0.04,
    cube_cell=56,
    cube_max_depth=2,
    cube_front_alpha=0.34,
)

TEXT_SMALL = dict(
    text="developed by:",
    font_path=FONT_SMALL,
    size=40,
    stroke=0,
    box=TEXT_SMALL_BOX,
    visual_x=350,
    visual_y=180,
    visual_w=277,
    visual_h=35,
    wave_amp=1.5,
    wave_wl=220.0,
    wave_x_amp=0.8,
    bulge_amp=1.8,
    bulge_sigma=21.0,
    depth=8.5,
    round_radius=3.6,
    ray_skew_x=-0.32,
    ray_skew_y=0.22,
    ring_wl=9.0,
    ring_alpha=0.72,
    ring_falloff=23.0,
    glow_near=8.0,
    glow_far=21.0,
    glow_a1=0.56,
    glow_a2=0.24,
    top_color=np.array([1.00, 1.00, 1.00], dtype=np.float32),
    bottom_color=np.array([0.70, 0.97, 1.00], dtype=np.float32),
    side_back=np.array([0.015, 0.12, 0.22], dtype=np.float32),
    side_front=np.array([0.04, 0.46, 0.62], dtype=np.float32),
    rim_strength=0.8,
    sheen_strength=0.24,
    body_gain=1.36,
    inner_glow=0.22,
    cube_cell=48,
    cube_max_depth=1,
    cube_front_alpha=0.10,
)


def raster_text_sdf_from_config(cfg):
    font = ImageFont.truetype(str(cfg["font_path"]), cfg["size"])
    return raster_text_sdf(cfg["text"], font, cfg["stroke"], cfg["box"], cfg["visual_x"], cfg["visual_y"])


def build_text_cubes(sdf: np.ndarray, cell: int, max_depth: int):
    """Adaptive quadtree-derived cube cells that track the warped text SDF."""
    h, w = sdf.shape
    nx = max(1, w // cell)
    ny = max(1, h // cell)
    cubes = []

    def sample(px: float, py: float) -> float:
        ix = int(min(max(px, 0.0), w - 1.001))
        iy = int(min(max(py, 0.0), h - 1.001))
        return float(sdf[iy, ix])

    def visit(x0: int, y0: int, size: int, depth: int):
        cx = x0 + size * 0.5
        cy = y0 + size * 0.5
        vals = [
            sample(cx, cy),
            sample(x0 + 3, y0 + 3),
            sample(x0 + size - 4, y0 + 3),
            sample(x0 + 3, y0 + size - 4),
            sample(x0 + size - 4, y0 + size - 4),
        ]
        mn, mx, cval = min(vals), max(vals), vals[0]
        boundary = mn < 2.2 and mx > -2.2
        if boundary and depth < max_depth:
            half = size // 2
            visit(x0, y0, half, depth + 1)
            visit(x0 + half, y0, half, depth + 1)
            visit(x0, y0 + half, half, depth + 1)
            visit(x0 + half, y0 + half, half, depth + 1)
            return
        if cval < -3.0:
            return  # solid interior: no stored octree node
        if (not boundary) and cval > size * 0.92 + 3.0:
            return  # too far from the glyph SDF to draw a cube
        cubes.append((float(cx), float(cy), float(size), depth, boundary, cval))

    for j in range(ny):
        for i in range(nx):
            visit(i * cell, j * cell, cell, 0)
    return cubes


def render_text_cubes(cfg, sdf: np.ndarray, ph: float):
    """Draw adaptive octree cubes around/over the 3D text glyphs.

    Returns (back_layer, front_layer) as local RGBA float patches. Back cubes
    (wireframe + translucent faces) sit behind the extruded letters; small
    boundary wireframe cubes are overlaid over the front face so the glyphs
    carry the same octree effect as the SDF blob logo.
    """
    h, w = sdf.shape
    cubes = build_text_cubes(sdf, int(cfg["cube_cell"]), int(cfg["cube_max_depth"]))
    gy, gx = np.gradient(sdf)
    ss = 2

    def draw_layer(front_only: bool):
        img = Image.new("RGBA", (w * ss, h * ss), (0, 0, 0, 0))
        draw = ImageDraw.Draw(img, "RGBA")
        ordered = sorted(cubes, key=lambda c: (-c[3], -c[2], c[1], c[0]))
        if not front_only:
            ordered = [c for c in ordered if c[4]] + [c for c in ordered if not c[4]]
        for cx, cy, size, depth, boundary, cval in ordered:
            if front_only:
                if not boundary or depth < int(cfg["cube_max_depth"]):
                    continue
            half = size * 0.43
            front = [(cx - half, cy - half), (cx + half, cy - half), (cx + half, cy + half), (cx - half, cy + half)]
            deformed = []
            for x, y in front:
                ix = int(min(max(x, 0.0), w - 1))
                iy = int(min(max(y, 0.0), h - 1))
                v = float(sdf[iy, ix])
                gxv = float(gx[iy, ix])
                gyv = float(gy[iy, ix])
                norm = max(math.hypot(gxv, gyv), 1.0e-4)
                amt = float(np.clip(v, -0.22 * size, 0.22 * size)) * 0.34
                amt *= 1.0 + 0.25 * math.sin(ph * 2.0 + v * 3.0)
                deformed.append((x - gxv / norm * amt, y - gyv / norm * amt))
            offx = size * 0.42
            offy = -size * 0.34
            back = [(x + offx, y + offy) for x, y in deformed]
            f = [(x * ss, y * ss) for x, y in deformed]
            b = [(x * ss, y * ss) for x, y in back]
            if front_only:
                alpha = int(255 * float(cfg["cube_front_alpha"]))
                for a, c in [(0, 1), (1, 2), (2, 3), (3, 0), (0, 4), (1, 5), (2, 6), (3, 7)]:
                    p0 = f[a] if a < 4 else b[a - 4]
                    p1 = f[c] if c < 4 else b[c - 4]
                    draw.line([p0, p1], fill=(120, 238, 255, alpha), width=1)
                continue
            if boundary:
                face_fill = (14, 72, 150, 66)
                edge = (105, 236, 255, 232)
                width = 2
            else:
                face_fill = (12, 52, 128, 90)
                edge = (54, 154, 232, 190)
                width = 2 if depth <= 1 else 1
            faces = (
                [f[0], f[1], f[2], f[3]],
                [b[0], b[1], b[2], b[3]],
                [f[0], f[1], b[1], b[0]],
                [f[1], f[2], b[2], b[1]],
                [f[2], f[3], b[3], b[2]],
                [f[3], f[0], b[0], b[3]],
            )
            fill_faces = (faces[2], faces[3], faces[0]) if not boundary else (faces[2], faces[3])
            for face in fill_faces:
                draw.polygon(face, fill=face_fill)
            for a, c in [(0, 1), (1, 2), (2, 3), (3, 0), (0, 4), (1, 5), (2, 6), (3, 7)]:
                p0 = f[a] if a < 4 else b[a - 4]
                p1 = f[c] if c < 4 else b[c - 4]
                draw.line([p0, p1], fill=edge, width=width)
            # back-face outline gives the cubes readable 3D volume
            draw.line([b[0], b[1], b[2], b[3], b[0]], fill=(edge[0], edge[1], edge[2], int(edge[3] * 0.72)), width=max(1, width - 1))
        return np.asarray(img.resize((w, h), Image.Resampling.LANCZOS)).astype(np.float32) / 255.0

    return draw_layer(False), draw_layer(True)


def render_text_3d(cfg, sdf_base: np.ndarray, ph: float, t: float) -> np.ndarray:
    """Render one 3D bold SDF-blob wordmark with octree cubes into a local RGBA patch."""
    x0, y0, w, h = cfg["box"]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    lx = xx + 0.5
    ly = yy + 0.5
    gx = lx + x0
    gy = ly + y0
    cy0 = cfg["visual_y"] + cfg["visual_h"] * 0.5

    # SDF blob animation: column wave + horizontal jelly wobble + travelling
    # metaball bulges subtracted from the distance field (letters inflate).
    dy = cfg["wave_amp"] * np.sin(2.0 * math.pi * (gx / cfg["wave_wl"] - t / DURATION))
    dy = dy + 1.6 * np.sin(2.0 * math.pi * (gx / (cfg["wave_wl"] * 0.43) + gy / 65.0 + t / 2.0))
    dx = cfg["wave_x_amp"] * np.sin(2.0 * math.pi * (gy / 70.0 - t / DURATION))
    bulge = np.zeros_like(gx)
    blobs = []
    for k in range(2):
        u = (t / DURATION + k * 0.5 + 0.07) % 1.0
        bx = cfg["visual_x"] + u * cfg["visual_w"]
        by = cy0 + 0.28 * cfg["visual_h"] * math.sin(2.0 * math.pi * u + k * 1.6)
        env = math.sin(math.pi * u) ** 0.8
        amp = cfg["bulge_amp"] * env * (0.78 + 0.22 * math.sin(2.0 * math.pi * (u + t / DURATION) + k))
        sigma = cfg["bulge_sigma"]
        bulge += amp * np.exp(-(((gx - bx) ** 2) / (2.0 * sigma * sigma) + ((gy - by) ** 2) / (2.0 * (sigma * 0.82) ** 2)))
        blobs.append((bx, by, amp, sigma))
    sdf = sample_bilinear(sdf_base, lx - dx, ly - dy) - bulge.astype(np.float32)
    glyph = np.clip(0.5 - sdf / 1.5, 0.0, 1.0).astype(np.float32)

    canvas = Canvas(w, h)
    outside = np.maximum(sdf, 0.0)
    # Outer glow behind the 3D letters.
    glow = np.exp(-outside / cfg["glow_near"]) * (1.0 - glyph) * cfg["glow_a1"]
    glow += np.exp(-outside / cfg["glow_far"]) * (1.0 - glyph) * cfg["glow_a2"]
    canvas.over(CYAN, glow.astype(np.float32))

    # Traveling SDF iso-contour rings.
    rings = np.power(0.5 + 0.5 * np.cos(2.0 * math.pi * sdf / cfg["ring_wl"] - ph), 8.0)
    ring_band = smoothstep(0.0, 2.4, sdf) * np.exp(-outside / cfg["ring_falloff"]) * cfg["ring_alpha"]
    canvas.over(CYAN, (rings * ring_band).astype(np.float32))

    # Octree cubes computed from the warped text SDF: wireframe/face cubes
    # surround the glyphs first; fine boundary cubes also overlay the faces.
    back_cubes, front_cubes = render_text_cubes(cfg, sdf, ph)
    canvas.over_image(back_cubes, 0, 0)

    # Real smoothed 3D SDF text: sphere-trace the rounded 3D glyph volume with
    # a 3D procedural material and raymarched volumetric lightning. No drop
    # shadow, no dark keyline and no stacked extrusion slices.
    text_rgb, text_alpha, emission_bloom = raymarch_text_3d(sdf, cfg, ph, x0, y0)
    canvas.over(text_rgb, text_alpha)
    # Soft volumetric lightning bloom bleeds around the glowing filaments.
    bloom_a = np.clip(emission_bloom * 0.34, 0.0, 0.62)
    canvas.over(np.array([0.55, 0.93, 1.0], dtype=np.float32), bloom_a.astype(np.float32))
    canvas.over_image(front_cubes, 0, 0)
    return np.dstack([canvas.rgb, canvas.a]).astype(np.float32)


# ---------------------------------------------------------------------------
# Ray animation (top-right-front laser pointing at the octree/SDF blob)
# ---------------------------------------------------------------------------


def add_sphere_traced_ray(canvas: Canvas, X, Y, ph, t, target):
    """Intense plasma rays from the wordmark accumulate in a glowing orb.

    The standalone beam is gone: a swarm of comet-like rays leaves the
    "hdlopesrocha" glyphs and streams into a luminous orb at the SDF-centre
    focus, swelling its accumulated energy. The orb carries its own lens flare
    (core, bloom, anamorphic streaks, star needles, chromatic halo rings)
    while the surface hole keeps its carved-wall burst, spikes and embers.
    """
    state = ray_state(round(float(ph), 9))
    tx, ty = state["hit_screen"]
    cx, cy = state["center_screen"]
    carve = state["carve"]
    hole_px = state["radius"] * LOGO_SCALE
    energy = orb_energy(round(float(ph), 9))
    warm_col = AMBER * 0.50 + WARM_WHITE * 0.50
    cool_col = CYAN * 0.48 + ICE * 0.52

    # Orb geometry: radius swells with accumulated ray energy.
    orb_r, rays = text_ray_paths(round(float(ph), 9))
    dxo = X - cx
    dyo = Y - cy
    r_o = np.hypot(dxo, dyo)

    # --- Soft outer aura of the accumulating orb (behind rays and hole) ---
    aura_w = orb_r * (3.6 + 1.7 * energy)
    aura_a = np.clip(
        np.exp(-((r_o / aura_w) ** 2)) * (0.26 + 0.26 * energy)
        + np.exp(-((r_o / (orb_r * 1.85)) ** 2)) * (0.34 + 0.24 * energy),
        0.0,
        1.0,
    )
    aura_col = AMBER[None, None, :] * (0.62 + 0.20 * energy) + CYAN[None, None, :] * (0.14 + 0.10 * (1.0 - energy))
    canvas.over(np.clip(aura_col, 0.0, 1.0).astype(np.float32), aura_a.astype(np.float32))

    # --- Hit burst on the octree SDF surface, energized around the hole ---
    hx = X - tx
    hy = Y - ty
    r = np.hypot(hx, hy)
    pulse = (0.86 + 0.14 * math.sin(ph * 4.0)) * (0.86 + 0.48 * carve)
    spark = np.exp(-(r / (5.2 * pulse)) ** 2) * (0.14 + 0.10 * carve)
    burst = np.exp(-(r / (24.0 * pulse)) ** 2) * (0.18 + 0.26 * carve)
    flare_len = 1.0 + 0.95 * carve
    flare = (
        np.exp(-(np.abs(hx) / (24.0 * flare_len) + np.abs(hy) / 1.7))
        + np.exp(-(np.abs(hy) / (20.0 * flare_len) + np.abs(hx) / 1.7))
    ) * 0.42 * (0.60 + 0.44 * carve) * pulse
    ring_u = (ph / (2.0 * math.pi)) % 1.0
    ring_r = (8.0 + 28.0 * ring_u) * (1.0 + 0.34 * carve)
    ring = np.exp(-((r - ring_r) / 1.9) ** 2) * (1.0 - ring_u) ** 1.4 * (0.34 + 0.42 * carve)
    spark_a2 = np.clip(spark + burst + flare + ring, 0.0, 1.0)
    spark_rgb = AMBER[None, None, :] + (WARM_WHITE - AMBER)[None, None, :] * np.clip(spark + 0.5 * flare, 0.0, 1.0)[..., None]
    canvas.over(np.clip(spark_rgb, 0.0, 1.0).astype(np.float32), spark_a2.astype(np.float32))

    entry_a = np.clip(
        (0.10 + 0.10 * carve) * np.exp(-((r / (6.0 + 2.5 * carve)) ** 2))
        + 0.15 * np.exp(-((r / (19.0 + 8.0 * carve)) ** 2)),
        0.0,
        1.0,
    )
    entry_rgb = WARM_WHITE * 0.66 + AMBER * 0.34
    canvas.over(np.clip(entry_rgb, 0.0, 1.0).astype(np.float32), entry_a.astype(np.float32))

    if carve > 0.04:
        theta = np.arctan2(hy, hx)
        spikes = np.zeros_like(r)
        n_spikes = 11
        for k in range(n_spikes):
            ang = 2.0 * math.pi * k / n_spikes + 0.25 * ph + 0.45 * math.sin(k * 2.3 + 0.4)
            r_in = hole_px * 0.45
            r_out = hole_px * (0.85 + 0.95 * carve) * (
                0.62 + 0.38 * (0.5 + 0.5 * math.sin(ph * 2.0 + k * 1.7))
            )
            dtheta = np.arctan2(np.sin(theta - ang), np.cos(theta - ang))
            ang_w = 0.032 + 0.028 * carve
            angular = np.exp(-((dtheta / ang_w) ** 2))
            t_rad = np.clip((r - r_in) / max(r_out - r_in, 1.0e-3), 0.0, 1.0)
            radial = np.where((r > r_in) & (r < r_out), np.maximum(np.sin(math.pi * t_rad), 0.0) ** 0.65, 0.0)
            spikes = np.maximum(
                spikes, angular * radial * (0.56 + 0.44 * (0.5 + 0.5 * math.sin(ph * 3.0 + k * 2.1)) ** 2)
            )
        spikes_a = np.clip(spikes * (0.60 + 0.68 * carve), 0.0, 1.0) * 0.92
        spikes_rgb = AMBER[None, None, :] * 0.44 + WARM_WHITE[None, None, :] * 0.56
        canvas.over(np.clip(spikes_rgb, 0.0, 1.0).astype(np.float32), spikes_a.astype(np.float32))

        embers = np.zeros_like(r)
        n_embers = 16
        for k in range(n_embers):
            ang = 2.0 * math.pi * k / n_embers - ph * 0.85 + 0.5 * math.sin(k * 1.9 + 1.0)
            rr = hole_px * (0.82 + 0.24 * math.sin(ph * 2.0 + k * 2.3) + 0.22 * carve)
            ex = tx + rr * math.cos(ang)
            ey = ty + rr * math.sin(ang)
            re = np.hypot(X - ex, Y - ey)
            embers += np.exp(-((re / 2.5) ** 2)) + 0.38 * np.exp(-((re / 5.8) ** 2))
        embers_a = np.clip(embers * (0.38 + 0.82 * carve), 0.0, 1.0)
        embers_rgb = ICE[None, None, :] * 0.56 + AMBER[None, None, :] * 0.44
        canvas.over(np.clip(embers_rgb, 0.0, 1.0).astype(np.float32), embers_a.astype(np.float32))

    # --- Intense plasma rays streaming from "hdlopesrocha" into the orb ---
    spark_w = np.zeros_like(X)
    spark_prem = np.zeros((X.shape[0], X.shape[1], 3), dtype=np.float32)
    PTS = np.stack((X, Y), axis=-1)

    for sx, sy, beat_x, beat_y, jx, jy, uhead, env in rays:
        if env < 0.015:
            continue
        u_tail = max(uhead - 0.33, 0.0)
        a_ray = np.zeros_like(X)
        u_ray = np.zeros_like(X)
        n_seg = 5
        for jseg in range(n_seg):
            u0 = u_tail + (uhead - u_tail) * (jseg / n_seg)
            u1 = u_tail + (uhead - u_tail) * ((jseg + 1) / n_seg)
            um = 0.5 * (u0 + u1)
            p0 = quad_bezier_xy(sx, sy, beat_x, beat_y, jx, jy, u0)
            p1 = quad_bezier_xy(sx, sy, beat_x, beat_y, jx, jy, u1)
            if float(np.dot(p1 - p0, p1 - p0)) < 1.0e-8:
                continue
            dseg = point_segment_distance(PTS, p0, p1)
            frac = (um - u_tail) / max(uhead - u_tail, 1.0e-4)
            decay = env * (0.10 + 0.90 * frac ** 1.30)
            width = 1.05 + 1.65 * frac
            a_seg = np.clip(
                np.exp(-((dseg / width) ** 2)) * decay
                + 0.34 * np.exp(-((dseg / (width * 2.6)) ** 2)) * decay,
                0.0,
                1.0,
            )
            better = a_seg > a_ray
            a_ray = np.where(better, a_seg, a_ray)
            u_ray = np.where(better, um, u_ray)
        head_x, head_y = quad_bezier_xy(sx, sy, beat_x, beat_y, jx, jy, uhead)
        dhead = np.hypot(X - head_x, Y - head_y)
        a_head = np.clip(
            1.12 * np.exp(-((dhead / 3.0) ** 2)) * env + 0.38 * np.exp(-((dhead / 7.2) ** 2)) * env,
            0.0,
            1.0,
        )
        better = a_head > a_ray
        a_ray = np.where(better, a_head, a_ray)
        u_ray = np.where(better, uhead, u_ray)
        cool_mix = np.clip(1.0 - u_ray / 0.20, 0.0, 1.0)
        colr = warm_col[None, None, :] * (1.0 - cool_mix[..., None]) + cool_col[None, None, :] * cool_mix[..., None]
        core_white = np.clip((a_ray - 0.32) / 0.55, 0.0, 1.0) ** 1.3
        colr = colr * (1.0 - 0.58 * core_white[..., None]) + WARM_WHITE[None, None, :] * (0.58 * core_white[..., None])
        spark_prem += colr * a_ray[..., None]
        spark_w += a_ray

    if float(spark_w.max()) > 1.0e-4:
        col_sp = np.clip(spark_prem / np.maximum(spark_w[..., None], 1.0e-4), 0.0, 1.0)
        alpha_sp = 1.0 - np.exp(-spark_w * 1.52)
        canvas.over(col_sp.astype(np.float32), np.clip(alpha_sp, 0.0, 1.0).astype(np.float32))

    # --- Accumulating orb body (glass shell over golden plasma core) ---
    radial = r_o / orb_r
    inside = np.clip(1.0 - radial * radial, 0.0, 1.0)
    nz = np.sqrt(inside)
    ang_o = np.arctan2(dyo, dxo)
    swirl = 0.5 + 0.5 * np.sin(ang_o * 3.0 - ph * 2.4 + radial * 8.5)
    swirl2 = 0.5 + 0.5 * np.sin(ang_o * 5.0 + ph * 3.0 - radial * 11.0)
    orb_deep = np.array([0.72, 0.24, 0.04], dtype=np.float32)
    orb_rim = np.array([0.32, 0.84, 1.00], dtype=np.float32)
    violet = np.array([0.66, 0.52, 1.00], dtype=np.float32)

    inner_glow = np.exp(-((radial / 0.52) ** 2))
    shell = np.exp(-((radial - 0.83) / 0.12) ** 2)
    edge_soft = 1.0 - smoothstep(0.93, 1.04, radial)
    body_rgb = (
        (orb_deep * 0.46 + AMBER * 0.54)[None, None, :] * (0.54 + 0.36 * nz[:, :, None])
        + AMBER[None, None, :] * (0.38 * swirl[:, :, None] * (0.55 + 0.45 * nz[:, :, None]))
        + WARM_WHITE[None, None, :] * (0.76 * inner_glow[:, :, None] * (0.84 + 0.26 * energy))
        + orb_rim[None, None, :] * ((0.52 * shell + 0.22 * (1.0 - nz) ** 2)[:, :, None] * (0.75 + 0.35 * energy))
        + violet[None, None, :] * (0.14 * swirl2[:, :, None] * (1.0 - inner_glow[:, :, None]))
    )
    body_a = np.clip(edge_soft * (0.90 + 0.08 * energy), 0.0, 0.97)
    canvas.over(np.clip(body_rgb, 0.0, 1.0).astype(np.float32), body_a.astype(np.float32))

    # Internal plasma filaments wrapping the orb.
    filament = np.exp(-(((swirl2 - 0.5) / 0.15) ** 2)) * (1.0 - smoothstep(0.85, 1.02, radial))
    canvas.over(
        np.clip(CYAN * 0.40 + WARM_WHITE * 0.60, 0.0, 1.0).astype(np.float32),
        np.clip(filament * (0.16 + 0.18 * energy), 0.0, 1.0).astype(np.float32),
    )

    # Warm inner bloom and white-hot core.
    bloom_r = orb_r * (1.9 + 0.9 * energy)
    bloom_a = np.clip(np.exp(-((r_o / bloom_r) ** 2)) * (0.36 + 0.30 * energy), 0.0, 1.0)
    canvas.over(np.clip(AMBER * 0.55 + WARM_WHITE * 0.45, 0.0, 1.0).astype(np.float32), bloom_a.astype(np.float32))
    core_r = orb_r * (0.40 + 0.12 * energy)
    core_a = np.clip(np.exp(-((r_o / core_r) ** 2)) * (0.80 + 0.20 * energy), 0.0, 1.0)
    canvas.over(np.clip(WARM_WHITE, 0.0, 1.0).astype(np.float32), core_a.astype(np.float32))

    # Glassy specular highlight on the orb shell.
    hx_spec = cx - orb_r * 0.34
    hy_spec = cy - orb_r * 0.36
    spec_r = np.hypot(X - hx_spec, Y - hy_spec)
    spec_a = np.clip(np.exp(-((spec_r / (orb_r * 0.16 + 1.0)) ** 2)) * 0.78, 0.0, 1.0)
    canvas.over(np.clip(ICE, 0.0, 1.0).astype(np.float32), spec_a.astype(np.float32))

    # --- Lens flare from the orb: anamorphic streaks, star needles, halos ---
    ey = 1.3 + 0.7 * energy
    streak_h = np.exp(-(np.abs(dxo) / (54.0 * (0.72 + 0.55 * energy))) ** 1.55) * np.exp(-((dyo / ey) ** 2))
    streak_v = np.exp(-(np.abs(dyo) / (27.0 * (0.68 + 0.42 * energy))) ** 1.6) * np.exp(-((dxo / (ey * 0.9)) ** 2))
    canvas.over(
        np.clip(AMBER * 0.28 + WARM_WHITE * 0.72, 0.0, 1.0).astype(np.float32),
        np.clip(streak_h * (0.48 + 0.34 * energy), 0.0, 1.0).astype(np.float32),
    )
    canvas.over(
        np.clip(CYAN * 0.55 + ICE * 0.45, 0.0, 1.0).astype(np.float32),
        np.clip(streak_v * (0.26 + 0.20 * energy), 0.0, 1.0).astype(np.float32),
    )

    theta_o = np.arctan2(dyo, dxo)
    star = np.zeros_like(r_o)
    for k in range(6):
        ang = k * math.pi / 3.0 + 0.28 * ph + 0.35 * math.sin(k * 1.7)
        dth = np.arctan2(np.sin(theta_o - ang), np.cos(theta_o - ang))
        star += np.exp(-((dth / (0.022 + 0.014 * energy)) ** 2))
    star_r = np.exp(-((r_o / (17.0 + 13.0 * energy)) ** 1.38)) * (r_o > 1.0)
    canvas.over(
        np.clip(WARM_WHITE * 0.55 + ICE * 0.45, 0.0, 1.0).astype(np.float32),
        np.clip(star * star_r * (0.38 + 0.34 * energy), 0.0, 1.0).astype(np.float32),
    )

    ring1_r = orb_r * (1.55 + 0.16 * math.sin(ph * 2.0 + 0.3))
    ring2_r = orb_r * (2.30 + 0.20 * math.sin(ph * 2.0 + 1.7))
    ring1 = np.exp(-((r_o - ring1_r) / (1.5 + 0.6 * energy)) ** 2)
    ring2 = np.exp(-((r_o - ring2_r) / (2.2 + 0.8 * energy)) ** 2)
    canvas.over(
        np.clip(CYAN * 0.72 + ICE * 0.28, 0.0, 1.0).astype(np.float32),
        np.clip(ring1 * (0.20 + 0.20 * energy), 0.0, 1.0).astype(np.float32),
    )
    canvas.over(
        np.clip(violet * 0.75 + CYAN * 0.25, 0.0, 1.0).astype(np.float32),
        np.clip(ring2 * (0.14 + 0.14 * energy), 0.0, 1.0).astype(np.float32),
    )

    # Orbiting sparks fed back into the orb's gravitational glow.
    for k in range(6):
        ang = ph * (1.0 + (k % 2)) + k * 2.399963
        rad_orb = orb_r * (1.18 + 0.34 * math.sin(ph * 2.0 + k * 1.4))
        oxp = cx + rad_orb * math.cos(ang)
        oyp = cy + rad_orb * math.sin(ang) * 0.72
        ro = np.hypot(X - oxp, Y - oyp)
        oa = np.clip(np.exp(-((ro / 1.8) ** 2)) + 0.30 * np.exp(-((ro / 4.2) ** 2)), 0.0, 1.0) * (0.35 + 0.30 * energy)
        canvas.over(np.clip(ICE * 0.6 + WARM_WHITE * 0.4, 0.0, 1.0).astype(np.float32), oa.astype(np.float32))


def add_text_spark_glints(canvas: Canvas, X, Y, ph):
    """Tiny bright emission glints across the wordmark glyphs feeding the rays."""
    _, paths = text_ray_paths(round(float(ph), 9))
    glint_a = np.zeros_like(X)
    for i, (sx, sy, *_rest) in enumerate(paths):
        rg = np.hypot(X - sx, Y - sy)
        pulse = 0.5 + 0.5 * math.sin(ph * 3.0 + i * 1.7)
        ga = (0.30 + 0.24 * pulse) * np.exp(-((rg / 3.0) ** 2)) + (0.10 + 0.06 * pulse) * np.exp(-((rg / 7.5) ** 2))
        glint_a = np.maximum(glint_a, np.clip(ga, 0.0, 1.0))
    glint_rgb = np.clip(CYAN * 0.34 + ICE * 0.66, 0.0, 1.0)
    canvas.over(glint_rgb.astype(np.float32), np.clip(glint_a, 0.0, 1.0).astype(np.float32))


# ---------------------------------------------------------------------------
# Frame assembly
# ---------------------------------------------------------------------------
_G: dict = {}


def init_globals():
    if "big_sdf" in _G:
        return
    _G["small_sdf"] = raster_text_sdf_from_config(TEXT_SMALL)
    _G["big_sdf"] = raster_text_sdf_from_config(TEXT_BIG)
    yy, xx = np.mgrid[0:ROI_H, 0:ROI_W].astype(np.float32)
    _G["X"] = (xx + 0.5).astype(np.float32)
    _G["Y"] = (yy + 0.5).astype(np.float32)


def composite_over_green(fg_rgb: np.ndarray, fg_a: np.ndarray) -> np.ndarray:
    a = np.clip(fg_a, 0.0, 1.0)[..., None]
    return np.clip(fg_rgb * a + GREEN[None, None, :] * (1.0 - a), 0.0, 1.0)


def chroma_key_preview(rgb: np.ndarray, key=(0.0, 1.0, 0.0), similarity=0.6, smoothness=0.2) -> np.ndarray:
    """Preview of the engine's green-dominance chroma key (straight-alpha RGBA)."""
    key = np.array(key, dtype=np.float32)
    dom = int(np.argmax(key))
    others = [c for c in range(3) if c != dom]
    d = rgb[..., dom]
    other = np.maximum(rgb[..., others[0]], rgb[..., others[1]])
    dominance = np.where(d > other, (d - other) / np.maximum(d, 1.0e-4), 0.0)
    threshold = 1.0 - similarity
    half = max(smoothness * 0.5, 1.0e-4)
    key_amount = smoothstep(threshold - half, threshold + half, dominance)
    matte = 1.0 - key_amount
    safe = np.maximum(matte, 1.0e-4)[..., None]
    fg = np.clip((rgb - (1.0 - matte[..., None]) * key[None, None, :]) / safe, 0.0, 1.0)
    spill = np.maximum(fg[..., others[0]], fg[..., others[1]])
    fg[..., dom] = np.minimum(fg[..., dom], spill)
    return np.dstack([fg, matte]).astype(np.float32)


def render_frame(index: int) -> Image.Image:
    init_globals()
    t = index / FPS
    ph = 2.0 * math.pi * t / DURATION
    X, Y = _G["X"], _G["Y"]

    canvas = Canvas(ROI_W, ROI_H)

    hit = blob_ray_hit_screen(ph)
    logo = render_logo_scene(ph)
    canvas.over_image(logo, 0, 0)

    for cfg, sdf in ((TEXT_BIG, _G["big_sdf"]), (TEXT_SMALL, _G["small_sdf"])):
        patch = render_text_3d(cfg, sdf, ph, t)
        canvas.over_image(patch, cfg["box"][0], cfg["box"][1])

    # Intense plasma rays stream from the wordmark into the accumulating orb
    # at the SDF centre; glints sit on the glyphs that emit them.
    ray_layer = Canvas(ROI_W, ROI_H)
    add_sphere_traced_ray(ray_layer, X, Y, ph, t, hit)
    canvas.over(ray_layer.rgb, ray_layer.a)
    add_text_spark_glints(canvas, X, Y, ph)

    roi_rgb = composite_over_green(canvas.rgb, canvas.a)
    frame = np.empty((HEIGHT, WIDTH, 3), dtype=np.uint8)
    frame[:, :] = (0, 255, 0)
    frame[ROI_Y:ROI_Y + ROI_H, ROI_X:ROI_X + ROI_W] = np.clip(roi_rgb * 255.0 + 0.5, 0, 255).astype(np.uint8)
    return Image.fromarray(frame, "RGB")


def render_frame_to_file(args):
    index, frames_dir = args
    init_globals()
    frame = render_frame(index)
    frame.save(Path(frames_dir) / f"frame_{index:04d}.png")
    return index


def save_preview_sheet(frames_dir: Path, out_path: Path) -> None:
    picks = [0, 20, 40, 60, 80, 100]
    tiles = []
    for idx in picks:
        frame = np.asarray(Image.open(frames_dir / f"frame_{idx:04d}.png").convert("RGB")).astype(np.float32) / 255.0
        rgba = chroma_key_preview(frame)
        row = []
        roi = (slice(ROI_Y, ROI_Y + ROI_H), slice(0, 980))
        for mode in ("dark", "checker", "white"):
            if mode == "dark":
                bg = np.full_like(frame, np.array([7, 17, 28], dtype=np.float32) / 255.0)
            elif mode == "white":
                bg = np.ones_like(frame)
            else:
                yy, xx = np.mgrid[0:HEIGHT, 0:WIDTH]
                cells = ((xx // 24 + yy // 24) % 2).astype(np.float32)
                bg = np.repeat(np.where(cells[..., None] > 0.5, 0.80, 0.58).astype(np.float32), 3, axis=2)
            comp = rgba[..., :3] * rgba[..., 3:4] + bg * (1.0 - rgba[..., 3:4])
            crop = comp[roi]
            tile = Image.fromarray(np.clip(crop * 255.0 + 0.5, 0, 255).astype(np.uint8), "RGB")
            tile = tile.resize((760, int(round(760 * ROI_H / 980))), Image.Resampling.LANCZOS)
            row.append(tile)
        tiles.append(row)
    tw, th = tiles[0][0].size
    sheet = Image.new("RGB", (tw * 3, th * len(picks)))
    for r, row in enumerate(tiles):
        for c, tile in enumerate(row):
            sheet.paste(tile, (c * tw, r * th))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--output", type=Path, default=Path("assets/branding/developed-by-banner.mp4"))
    parser.add_argument("--frames-dir", type=Path, default=Path("logs/branding-banner/frames"))
    parser.add_argument("--preview", type=Path, default=Path("logs/branding-banner/preview.png"))
    parser.add_argument("--crf", type=int, default=14)
    parser.add_argument("--jobs", type=int, default=min(8, multiprocessing.cpu_count()))
    parser.add_argument("--preview-only", action="store_true", help="render only preview frames")
    args = parser.parse_args()

    if shutil.which("ffmpeg") is None:
        raise SystemExit("ffmpeg is required")

    init_globals()
    args.frames_dir.mkdir(parents=True, exist_ok=True)
    for old in args.frames_dir.glob("frame_*.png"):
        old.unlink()

    t0 = time.time()
    indices = [0, 20, 40, 60, 80, 100] if args.preview_only else list(range(FRAMES))
    if args.jobs > 1:
        ctx = multiprocessing.get_context("fork")
        with ProcessPoolExecutor(max_workers=args.jobs, mp_context=ctx) as pool:
            for done, _ in enumerate(pool.map(render_frame_to_file, [(i, str(args.frames_dir)) for i in indices]), 1):
                if done % 10 == 0 or done == len(indices):
                    print(f"rendered {done}/{len(indices)} frames in {time.time() - t0:.1f}s", flush=True)
    else:
        for i in indices:
            render_frame_to_file((i, str(args.frames_dir)))
    print(f"frame rendering finished in {time.time() - t0:.1f}s", flush=True)

    if not args.preview_only:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        cmd = [
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
            "-framerate", str(FPS),
            "-i", str(args.frames_dir / "frame_%04d.png"),
            "-c:v", "libx264", "-preset", "slow", "-crf", str(args.crf),
            "-pix_fmt", "yuv420p", "-movflags", "+faststart",
            "-color_primaries", "bt709", "-color_trc", "bt709", "-colorspace", "bt709",
            "-an", str(args.output),
        ]
        subprocess.run(cmd, check=True)
    save_preview_sheet(args.frames_dir, args.preview)
    print(f"wrote {args.output} ({FRAMES} frames, {WIDTH}x{HEIGHT} @ {FPS} fps)")
    print(f"frames: {args.frames_dir}")
    print(f"keyed preview sheet: {args.preview}")


if __name__ == "__main__":
    main()
