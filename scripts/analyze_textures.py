#!/usr/bin/env python3
"""Analyse every loaded source material pack and write a design report.

Reads the 113 packs in exact ``src/geometry/materials/SceneMaterialTable.cpp`` order (the
optional ``VisibilityTest`` test pack is excluded), joins family/subtype data
from ``src/geometry/procedural/ProceduralTextureCatalog.cpp`` and
``src/geometry/procedural/ProceduralTextureFamily.cpp``, measures all five maps (albedo,
height, normal, occlusion, roughness), derives a wetness/water indicator and a
suggested procedural SDF technique per pack, and writes
``docs/specs/procedural_texture_analysis.md`` (optionally JSON).

Default run (from the repository root)::

    python3 scripts/analyze_textures.py

Options::

    python3 scripts/analyze_textures.py --json logs/texture_analysis.json
    python3 scripts/analyze_textures.py --limit 8 --report /tmp/report.md
    python3 scripts/analyze_textures.py --quick

Only the two files owned by this task are written: the report and optional JSON.
The script never modifies shaders or C++ sources.
"""

from __future__ import annotations

import argparse
import json
import math
import re
from pathlib import Path
from typing import Any

import numpy as np
from PIL import Image

# ---------------------------------------------------------------------------
# Repository parsing
# ---------------------------------------------------------------------------

REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_REPORT = REPO_ROOT / "docs" / "specs" / "procedural_texture_analysis.md"
DEFAULT_JSON = REPO_ROOT / "logs" / "procedural_texture_analysis.json"


class MaterialPack:
    """One source pack with its catalogue family/subtype metadata."""

    def __init__(self, index: int, name: str, family: str,
                 family_display: str, subtype: int, subtype_name: str,
                 description: str, readme_text: str) -> None:
        self.index = index
        self.name = name
        self.family = family
        self.family_display = family_display
        self.subtype = subtype
        self.subtype_name = subtype_name
        self.description = description
        self.readme_text = readme_text


def parse_family_metadata() -> tuple[list[str], dict[str, str], dict[str, list[str]]]:
    hpp = (REPO_ROOT / "services" / "ProceduralTextureFamily.hpp").read_text(
        encoding="utf-8")
    cpp = (REPO_ROOT / "services" / "ProceduralTextureFamily.cpp").read_text(
        encoding="utf-8")

    enum_match = re.search(
        r"enum class ProceduralTextureFamily\s*:\s*uint32_t\s*\{(.*?)\};",
        hpp, re.S)
    if not enum_match:
        raise RuntimeError("Could not parse ProceduralTextureFamily enum")
    enum_body = enum_match.group(1).replace("\n", ",")
    enum_names = []
    for item in enum_body.split(","):
        item = item.strip()
        if not item:
            continue
        name = item.split("=", 1)[0].strip()
        if name and name != "Count":
            enum_names.append(name)

    display_names = dict(re.findall(
        r'case\s+ProceduralTextureFamily::(\w+)\s*:\s*return\s+"([^"]+)";',
        hpp))

    subtype_tables: dict[str, list[str]] = {}
    tables = re.findall(r"SubtypeTable\{\{\{(.*?)\}\}\s*,\s*(\d+)\}", cpp, re.S)
    if len(tables) != len(enum_names):
        raise RuntimeError(
            f"Expected {len(enum_names)} subtype tables, found {len(tables)}")
    for family, (block, _count) in zip(enum_names, tables):
        names = re.findall(r'"([^"]+)"', block)
        subtype_tables[family] = names
    return enum_names, display_names, subtype_tables


def parse_catalog() -> dict[str, tuple[str, int]]:
    text = (REPO_ROOT / "services" / "ProceduralTextureCatalog.cpp").read_text(
        encoding="utf-8")
    match = re.search(
        r"kTable\s*=\s*\{\{(.*?)\n\s*\}\};", text, re.S)
    if not match:
        raise RuntimeError("Could not parse ProceduralTextureCatalog kTable")
    entries = re.findall(
        r'\{\s*"([^"]+)"\s*,\s*F::(\w+)\s*,\s*(\d+)\s*\}', match.group(1))
    if not entries:
        raise RuntimeError("ProceduralTextureCatalog kTable is empty")
    return {name: (family, int(subtype)) for name, family, subtype in entries}


def parse_pack_order() -> list[str]:
    text = (REPO_ROOT / "scenes" / "SceneMaterialTable.cpp").read_text(
        encoding="utf-8")
    match = re.search(
        r"std::vector<SceneTextureTriple>\s+triples\s*=\s*\{(.*?)\n\s*\};",
        text, re.S)
    if not match:
        raise RuntimeError("Could not parse sceneTextureTriples() initializer")
    names = re.findall(
        r'"assets/textures/([^/"]+)/COLOR\.(?:jpg|jpeg|png)"', match.group(1))
    # The visibility test pack is appended only under VULKAN_VISIBILITY_TEST
    # and is not one of the 113 loaded material packs.
    names = [n for n in names if n != "VisibilityTest"]
    seen: set[str] = set()
    ordered: list[str] = []
    for name in names:
        if name not in seen:
            seen.add(name)
            ordered.append(name)
    return ordered


def read_pack_description(name: str) -> tuple[str, str]:
    readme_path = REPO_ROOT / "assets" / "textures" / name / "README.md"
    if not readme_path.exists():
        return name.replace("_", " "), ""
    text = readme_path.read_text(encoding="utf-8")
    readme_lines = text
    body = text.split("\n", 1)[1].strip() if "\n" in text else text
    paragraph = body.split("\n\n", 1)[0]
    one_line = " ".join(paragraph.split())
    # Keep the source pack's short material description only; drop usage /
    # catalogue appendix sentences that follow it.
    one_line = re.split(
        r";\s*scene texture-array layer|\.\s+(?:Painted|Used as|The folder|An alternative|Available)",
        one_line, maxsplit=1)[0]
    one_line = one_line.strip().rstrip(".")
    return one_line or name.replace("_", " "), readme_lines


def load_packs() -> list[MaterialPack]:
    _, display_names, subtype_tables = parse_family_metadata()
    catalog = parse_catalog()
    order = parse_pack_order()

    if len(order) != len(catalog):
        raise RuntimeError(
            f"Pack order ({len(order)}) and catalogue ({len(catalog)}) differ")
    missing = sorted(set(order) - set(catalog))
    if missing:
        raise RuntimeError(f"Packs missing from catalogue: {missing}")

    packs: list[MaterialPack] = []
    for index, name in enumerate(order):
        family, subtype = catalog[name]
        subtype_name = subtype_tables.get(family, [])
        name_for_subtype = (subtype_name[subtype]
                            if subtype < len(subtype_name) else "Unknown")
        description, readme_text = read_pack_description(name)
        packs.append(MaterialPack(
            index=index,
            name=name,
            family=family,
            family_display=display_names.get(family, family),
            subtype=subtype,
            subtype_name=name_for_subtype,
            description=description,
            readme_text=readme_text,
        ))
    return packs


# ---------------------------------------------------------------------------
# Image statistics
# ---------------------------------------------------------------------------

def load_rgb(path: Path, quick: bool) -> np.ndarray:
    with Image.open(path) as image:
        image = image.convert("RGB")
        if quick and max(image.size) > 512:
            scale = 512.0 / max(image.size)
            image = image.resize(
                (max(1, round(image.width * scale)),
                 max(1, round(image.height * scale))),
                Image.Resampling.BOX)
        return np.asarray(image, dtype=np.float32) / 255.0


def load_red_channel(path: Path, quick: bool) -> np.ndarray:
    with Image.open(path) as image:
        if quick and max(image.size) > 512:
            scale = 512.0 / max(image.size)
            image = image.resize(
                (max(1, round(image.width * scale)),
                 max(1, round(image.height * scale))),
                Image.Resampling.BOX)
        array = np.asarray(image)
    if array.ndim == 3:
        array = array[..., 0]
    return array.astype(np.float32) / 255.0


def srgb_to_linear(values: np.ndarray) -> np.ndarray:
    values = np.clip(values, 0.0, 1.0)
    return np.where(values <= 0.04045,
                    values / 12.92,
                    ((values + 0.055) / 1.055) ** 2.4).astype(np.float32)


def linear_to_srgb(values: np.ndarray) -> np.ndarray:
    values = np.clip(values, 0.0, 1.0)
    return np.where(values <= 0.0031308,
                    12.92 * values,
                    1.055 * (values ** (1.0 / 2.4)) - 0.055)


def rgb_to_hex(linear_rgb: np.ndarray) -> str:
    srgb = linear_to_srgb(np.asarray(linear_rgb, dtype=np.float64))
    r, g, b = (int(round(float(v) * 255.0)) for v in srgb[:3])
    return f"#{max(0, min(255, r)):02x}{max(0, min(255, g)):02x}{max(0, min(255, b)):02x}"


def _pearson(a: np.ndarray, b: np.ndarray) -> float:
    """Pearson correlation over a deterministic spatial subsample."""
    step = max(1, min(a.shape) // 512)
    aa = a[::step, ::step].astype(np.float64).ravel()
    bb = b[::step, ::step].astype(np.float64).ravel()
    if aa.size < 8 or float(aa.std()) < 1e-7 or float(bb.std()) < 1e-7:
        return 0.0
    value = float(np.corrcoef(aa, bb)[0, 1])
    if math.isnan(value):
        return 0.0
    return max(-1.0, min(1.0, value))


def _periodic_box3(field: np.ndarray) -> np.ndarray:
    total = field.copy()
    for axis in (0, 1):
        total += np.roll(field, 1, axis=axis)
        total += np.roll(field, -1, axis=axis)
    total += np.roll(np.roll(field, 1, 0), 1, 1)
    total += np.roll(np.roll(field, 1, 0), -1, 1)
    total += np.roll(np.roll(field, -1, 0), 1, 1)
    total += np.roll(np.roll(field, -1, 0), -1, 1)
    return total / 9.0


def kmeans_palette(linear_rgb: np.ndarray, k: int = 3, iterations: int = 12,
                   quick: bool = False) -> list[dict[str, Any]]:
    """Deterministic k-means (k-means++ init) in linear RGB, 3 colours."""
    height, width = linear_rgb.shape[:2]
    target_samples = 1024 if quick else 4096
    step = max(1, int(math.sqrt(height * width / target_samples)))
    samples = linear_rgb[::step, ::step].reshape(-1, 3).astype(np.float32)
    if samples.shape[0] > target_samples:
        stride = samples.shape[0] / target_samples
        samples = samples[np.floor(np.arange(target_samples) * stride).astype(int)]
    if samples.size == 0:
        samples = np.zeros((1, 3), dtype=np.float32)

    rng = np.random.default_rng(20261216)
    centers = np.empty((k, 3), dtype=np.float32)
    centers[0] = samples[rng.integers(samples.shape[0])]
    for cluster in range(1, k):
        distances = np.min(
            np.sum((samples[:, None, :] - centers[None, :cluster, :]) ** 2, axis=2),
            axis=1)
        total = float(distances.sum())
        if total > 1e-12:
            centers[cluster] = samples[rng.choice(
                samples.shape[0], p=distances / total)]
        else:
            centers[cluster] = samples[rng.integers(samples.shape[0])]

    iterations = 6 if quick else iterations
    labels = np.zeros(samples.shape[0], dtype=np.int64)
    for _ in range(iterations):
        distances = np.sum(
            (samples[:, None, :] - centers[None, :, :]) ** 2, axis=2)
        labels = np.argmin(distances, axis=1)
        new_centers = centers.copy()
        for cluster in range(k):
            mask = labels == cluster
            if bool(mask.any()):
                new_centers[cluster] = samples[mask].mean(axis=0)
            else:
                worst = int(np.max(distances[np.arange(samples.shape[0]), labels]))
                new_centers[cluster] = samples[worst]
        if float(np.max(np.abs(new_centers - centers))) < 1e-5:
            centers = new_centers
            break
        centers = new_centers

    distances = np.sum((samples[:, None, :] - centers[None, :, :]) ** 2, axis=2)
    labels = np.argmin(distances, axis=1)
    counts = np.bincount(labels, minlength=k).astype(np.float64)
    weights = counts / max(1.0, float(counts.sum()))
    order = np.argsort(-weights)
    palette = []
    for idx in order:
        centroid = centers[int(idx)].astype(np.float64)
        palette.append({
            "hex": rgb_to_hex(centroid),
            "linear_rgb": [float(v) for v in centroid],
            "weight": float(weights[int(idx)]),
        })
    return palette


def albedo_stats(rgb_srgb: np.ndarray, quick: bool) -> dict[str, Any]:
    linear = srgb_to_linear(rgb_srgb)
    flat = linear.reshape(-1, 3)
    mean_linear = flat.mean(axis=0)
    median_linear = np.median(flat, axis=0)
    luminance = linear @ np.array([0.2126, 0.7152, 0.0722],
                                  dtype=np.float32)
    lum_mean = float(luminance.mean())
    lum_std = float(luminance.std())
    p5, p95 = np.percentile(luminance, [5.0, 95.0])
    contrast = float(p95 - p5)

    max_c = rgb_srgb.max(axis=2)
    min_c = rgb_srgb.min(axis=2)
    delta = max_c - min_c
    saturation = np.where(max_c > 1e-6, delta / np.maximum(max_c, 1e-6), 0.0)
    sat_mean = float(saturation.mean())
    sat_std = float(saturation.std())

    # Hue in sRGB HSV, circularly averaged weighted by chroma (delta) so grey
    # pixels do not pollute the dominant hue.
    r, g, b = rgb_srgb[..., 0], rgb_srgb[..., 1], rgb_srgb[..., 2]
    hue = np.zeros_like(max_c)
    nz = delta > 1e-6
    red_max = nz & (max_c == r)
    green_max = nz & (max_c == g) & ~red_max
    blue_max = nz & ~red_max & ~green_max
    hue[red_max] = ((g[red_max] - b[red_max]) / delta[red_max]) % 6.0
    hue[green_max] = ((b[green_max] - r[green_max]) / delta[green_max]) + 2.0
    hue[blue_max] = ((r[blue_max] - g[blue_max]) / delta[blue_max]) + 4.0
    hue = hue / 6.0
    weights = delta.astype(np.float64)
    weight_total = float(weights.sum())
    if weight_total > 1e-9:
        angles = hue.astype(np.float64) * (2.0 * math.pi)
        cos_mean = float((weights * np.cos(angles)).sum() / weight_total)
        sin_mean = float((weights * np.sin(angles)).sum() / weight_total)
        hue_mean = math.degrees(math.atan2(sin_mean, cos_mean)) % 360.0
        resultant = min(1.0, math.hypot(cos_mean, sin_mean))
        if resultant <= 1e-4:
            hue_spread = 180.0
        else:
            hue_spread = math.degrees(
                math.sqrt(max(0.0, -2.0 * math.log(resultant))))
    else:
        hue_mean = 0.0
        hue_spread = 0.0

    palette = kmeans_palette(linear, k=3, quick=quick)

    return {
        "mean_linear_rgb": [float(v) for v in mean_linear],
        "median_linear_rgb": [float(v) for v in median_linear],
        "luminance_mean": lum_mean,
        "luminance_std": lum_std,
        "contrast_p95_p5": contrast,
        "saturation_mean": sat_mean,
        "saturation_std": sat_std,
        "hue_mean_deg": hue_mean,
        "hue_spread_deg": hue_spread,
        "hue_reliable": sat_mean >= 0.06,
        "palette": palette,
    }


def height_stats(height: np.ndarray) -> dict[str, Any]:
    mean = float(height.mean())
    std = float(height.std())
    p5, p95 = np.percentile(height, [5.0, 95.0])
    h, w = height.shape
    gx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
    gy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    # Resolution-independent tile slope (height units across one full tile).
    gradient_energy = float(np.mean((gx * w) ** 2 + (gy * h) ** 2))
    gradient_rms = math.sqrt(max(0.0, gradient_energy))
    return {
        "mean": mean,
        "std": std,
        "p5": float(p5),
        "p95": float(p95),
        "robust_range_p5_p95": float(p95 - p5),
        "gradient_energy": gradient_energy,
        "gradient_rms": gradient_rms,
    }


def normal_stats(normal_rgb: np.ndarray) -> dict[str, Any]:
    normal = normal_rgb * 2.0 - 1.0
    length = np.linalg.norm(normal, axis=2, keepdims=True)
    valid = length > 1e-4
    normal = np.where(valid, normal / np.maximum(length, 1e-4),
                      np.array([0.0, 0.0, 1.0], dtype=np.float32))
    nx, ny, nz = normal[..., 0], normal[..., 1], normal[..., 2]
    tilt = np.degrees(np.arccos(np.clip(nz, -1.0, 1.0)))
    bx = _periodic_box3(nx)
    by = _periodic_box3(ny)
    residual = np.sqrt(np.mean((nx - bx) ** 2 + (ny - by) ** 2))
    hf_detail = math.degrees(math.asin(float(np.clip(residual, 0.0, 1.0))))
    return {
        "mean_tilt_deg": float(tilt.mean()),
        "p95_tilt_deg": float(np.percentile(tilt, 95.0)),
        "flat_deviation_rms_xy": float(np.sqrt(np.mean(nx ** 2 + ny ** 2))),
        "hf_detail_deg": hf_detail,
    }


def occlusion_stats(occlusion: np.ndarray) -> dict[str, Any]:
    p5 = float(np.percentile(occlusion, 5.0))
    return {
        "mean": float(occlusion.mean()),
        "occluded_fraction_lt_0_7": float(np.mean(occlusion < 0.7)),
        "cavity_strength_1_minus_p5": float(1.0 - p5),
        "p5": p5,
    }


def roughness_stats(roughness: np.ndarray, height: np.ndarray,
                    occlusion: np.ndarray) -> dict[str, Any]:
    return {
        "mean": float(roughness.mean()),
        "std": float(roughness.std()),
        "low_fraction_lt_0_35": float(np.mean(roughness < 0.35)),
        "high_fraction_gt_0_75": float(np.mean(roughness > 0.75)),
        "corr_height_roughness": _pearson(height, roughness),
        "corr_roughness_occlusion": _pearson(roughness, occlusion),
    }


# ---------------------------------------------------------------------------
# Wetness derivation
# ---------------------------------------------------------------------------

def derive_wetness(name: str, description: str, family: str, height: dict[str, Any],
                   roughness: dict[str, Any], occlusion: dict[str, Any]) -> dict[str, Any]:
    name_l = name.lower()
    desc_l = description.lower()
    r_mean = roughness["mean"]
    r_std = roughness["std"]
    r_min_low = roughness["low_fraction_lt_0_35"]
    corr_hr = roughness["corr_height_roughness"]
    corr_ro = roughness["corr_roughness_occlusion"]
    uniform_rough = r_std < 0.015

    # Token model: actual water/mud/flesh names plus descriptive wet wording.
    token_tags: list[str] = []
    token_weight = 0.0
    for token, weight in (
        ("wet", 1.0), ("water", 1.0), ("puddle", 1.0), ("slurry", 1.0),
        ("river", 0.65), ("sea", 0.65), ("ocean", 0.65),
        ("mud", 0.55), ("flesh", 0.55),
        ("lava", 0.35), ("snow", 0.25), ("ice", 0.25),
    ):
        if token in name_l:
            token_tags.append(token)
            token_weight = max(token_weight, weight)
    if "wet" in desc_l:
        token_tags.append("desc:wet")
        token_weight = max(token_weight, 0.85)
    if "standing water" in desc_l or "puddle" in desc_l:
        token_tags.append("desc:puddle")
        token_weight = max(token_weight, 1.0)
    if "slurry" in desc_l:
        token_tags.append("desc:slurry")
        token_weight = max(token_weight, 1.0)
    if "moist" in desc_l or "damp" in desc_l:
        token_tags.append("desc:damp")
        token_weight = max(token_weight, 0.75)

    # Data evidence: low roughness + spatial alignment with low height and
    # occluded cavities. Data alone also lights up dry polish/glaze, hence the
    # token gate; the score is reported for every pack to expose lookalikes.
    rough_score = float(np.clip((0.75 - r_mean) / 0.65, 0.0, 1.0))
    spatial_score = float(np.clip(
        0.5 + 0.35 * corr_hr + 0.15 * corr_ro, 0.0, 1.0))
    low_score = float(np.clip(r_min_low, 0.0, 1.0))
    data_score = float(np.clip(
        rough_score * (0.35 + 0.65 * spatial_score) * (0.5 + 0.5 * low_score),
        0.0, 1.0))
    if uniform_rough:
        # A constant roughness map carries no spatial wetness information.
        data_score *= 0.35
    combined_score = float(np.clip(
        0.60 * token_weight + 0.40 * data_score, 0.0, 1.0))

    flag_visible_wet = False
    fluid_non_water = False
    frozen = False
    category = "dry"
    target = 0.0
    note = ""

    if "lava" in name_l:
        category = "LAVA FLUID (non-water)"
        fluid_non_water = True
        target = 0.05
        note = ("molten fissures/glow are a non-water fluid accent; "
                "keep water wetness low")
    elif ("snow" in name_l or "ice" in name_l) and not (
            data_score > 0.65 and r_min_low > 0.5):
        category = "SNOW (frozen, no film)"
        frozen = True
        target = 0.0
        note = "frozen snow token; source roughness is high/dry, no wet film"
    elif ("wet" in name_l or "slurry" in name_l or "puddle" in name_l
          or "water" in name_l or "standing water" in desc_l
          or ("wet" in desc_l and ("mud" in name_l or "flesh" in name_l
                                   or "ground" in name_l))):
        flag_visible_wet = True
        if ("standing water" in desc_l or "puddle" in desc_l
                or ("wet" in name_l and height["std"] < 0.08
                    and corr_hr > 0.5 and r_min_low > 0.15)):
            category = "PUDDLES + WET FILM"
            target = 0.85
            note = "visible standing water in low basins + damp film"
        elif "pebble" in name_l or "rock" in name_l or corr_ro > 0.25:
            category = "WET FILM + CREVICE WATER"
            target = 0.80
            note = "wet film on solids + water sheen in low/occluded crevices"
        elif "mud" in name_l:
            category = "WET FILM (plate sheen)"
            target = 0.60
            note = "damp mud plate sheen; no standing puddle target"
        else:
            category = "WET FILM"
            target = 0.60
            note = "visible damp film without deep standing water"
    elif "flesh" in name_l:
        flag_visible_wet = True
        category = "WET FILM (moist ridges)"
        target = 0.55
        note = "moist organic sheen on raised maze ridges; no puddles"
    elif "mud" in name_l:
        if "wet" in desc_l or "damp" in desc_l or "moist" in desc_l:
            flag_visible_wet = True
            category = "WET FILM (plate sheen)"
            target = 0.60
            note = "damp mud film; no standing puddle target"
        else:
            category = "DAMP TRACE (not visible film)"
            target = 0.15
            note = ("mud token without wet description; dry-cracked rocky look, "
                    "no water/puddle target")
    elif r_min_low >= 0.5 or r_mean < 0.30:
        category = "dry gloss lookalike"
        target = 0.0
        note = "low-rough gloss from glaze/polish or source map, not water"
    else:
        category = "dry"
        target = 0.0

    if uniform_rough and not flag_visible_wet and not fluid_non_water and not frozen:
        note = (note + "; " if note else "") + (
            f"uniform rough map (mu {r_mean:.2f}, sigma {r_std:.2f}) cannot support wetness")

    return {
        "tokens": token_tags,
        "token_weight": token_weight,
        "rough_data_score": data_score,
        "combined_score": combined_score,
        "category": category,
        "target": target,
        "flag_visible_wet": flag_visible_wet,
        "is_non_water_fluid": fluid_non_water,
        "is_frozen": frozen,
        "note": note,
    }


# ---------------------------------------------------------------------------
# Technique suggestion and composition notes
# ---------------------------------------------------------------------------

INTERSECTION_RATIONALES = {
    "Rough_rock_021": "strata bands intersect fractured rock cells + chips",
    "Canyon_Rock_001": "horizontal strata slabs intersect fracture-cell blocks",
    "Rough_rock_006": "fractured rock body intersect strata/cell constraints",
    "Rough_rock_018": "stratified fracture cells intersect rock volume",
    "Rough_rock_001": "stratified fracture cells intersect rock volume",
    "Sapphire_001": "intersecting facet planes define crystal shards",
    "Crystal_Metal_001": "intersecting facet planes define crystal/metal shards",
    "Plastic_Mesh_001": "grip plate intersect/carve through-hole lattice",
    "Ground_Wet_002": "water-level plane intersects terrain basins (puddles) + wet film",
    "Ground_Wet_003": "water-level plane intersects low mud basins (puddles) + film",
    "Abstract_006": "crossed diagonal band fields intersect into diamond grid",
}

SHIFT_RATIONALES = {
    "Ground_Dirt_007": "continuous compacted soil height/grain field",
    "Dirt_006": "continuous compacted dirt height/grain field",
    "Snow_001": "continuous snow-drift height field",
    "Sand_007": "continuous ripple/grain height field",
    "Sand_002": "continuous coarse sand height/grain field",
    "Stone_Tiles_003": "flat split-stone mosaic; height ~0, pattern/normal only",
    "Stone_Tiles_004": "flat travertine tile floor; seams/motif via masks",
    "Tiles_Stone_006": "plain flat stone tile; height/normal ~0",
    "Portuguese_Tiles_006": "flat painted blue floral tile; height constant",
    "Tiles_028": "flat tiles with colour insets; height constant",
    "Azulejos_005": "ornate flat glaze pattern; height constant",
    "Tiles_027": "flat white/grey tile pattern; height constant",
    "Tiles_Azulejos_004": "painted floral tile motif; low relief (<0.06)",
    "Tiles_Azulejos_004a": "painted red floral motif; low relief (<0.06)",
    "Tiles_015": "ornate painted tile motif; low relief (<0.03)",
    "Azulejos_003": "flat painted blue/white azulejo; low relief",
    "Azulejos_002": "flat colourful painted azulejo; low relief",
    "Wood_015": "continuous anisotropic grain/fissure field",
    "Bark_004": "smooth fibrous bark; continuous fibre field",
    "Metal_Plate_011": "flat patterned plate; height constant, masks only",
    "Metal_Panels_009": "flat metal-panel seams; low relief (<0.03)",
    "Sci-fi_Floor_002": "low-relief dark floor panels; seams/rust via masks",
    "Sci-fi_Floor_001": "low-relief embossed floor panels; pattern via masks",
    "Linoleum_Floor_001": "flat checker linoleum; height ~0, albedo pattern",
    "Asphalt_001": "continuous micro-aggregate height/grain field",
    "Wall_Plaster_001": "continuous mottled plaster noise/microrelief",
    "Plaster_Rough_001": "continuous stucco granular field; normal carries relief",
    "Plaster_002": "continuous fine plaster microrelief",
    "Plaster_001": "continuous smooth plaster microrelief; height ~0",
    "Abstract_Organic_005": "continuous wavy maze height field",
}

CATALOG_MISMATCHES = {
    "Mud_001": "catalogue subtype Dry Cracked Mud conflicts with wet source",
    "Pavement_Brick_001": "catalogue subtype Basket Weave Brick vs herringbone description",
    "Pavement_006": "catalogue subtype Brick Pavers vs flagstone description",
    "Portuguese_Floor_001": "catalogue subtype Portuguese Wave Paving vs mosaic tile description",
    "Stone_Tiles_004": "catalogue subtype Running Bond Brick vs travertine floor description",
    "Stone_Tiles_003": "catalogue subtype Flagstone vs split-stone mosaic description",
    "Stone_Path_002": "catalogue subtype Cobblestone vs stone path slabs description",
    "Stone_Path_003": "catalogue subtype Rubble Stone vs stone path slabs description",
    "Abstract_006": "catalogue subtype Plaid Abstract vs diamond grid description",
    "Wood_007": "catalogue subtype Raw Wood Grain vs plank description; height constant",
}


def classify_technique(pack: MaterialPack) -> tuple[str, str]:
    name = pack.name
    if name in INTERSECTION_RATIONALES:
        return ("I", INTERSECTION_RATIONALES[name])
    if name in SHIFT_RATIONALES:
        return ("S", SHIFT_RATIONALES[name])

    desc = pack.description.lower()
    name_l = name.lower()
    family = pack.family
    subtype = pack.subtype

    if family == "Ground":
        if ("leaf" in name_l or "leav" in name_l or "litter" in desc
                or "forest" in name_l):
            if "root" in desc:
                return ("U", "soil body + root capsules union")
            if "litter" in desc or "leaf" in name_l or "leav" in name_l:
                return ("U", "soil body + flattened leaf-card ellipsoids")
            return ("U", "soil body + moss/leaf clump union")
        if "stone" in desc or "rock" in desc:
            return ("U", "soil body + embedded stone ellipsoids")
        return ("S", "continuous soil height/grain field")
    if family == "Grass":
        if "dirt" in desc or "soil" in desc:
            return ("U", "soil/dirt patches + blade capsule union")
        if "dry" in desc:
            return ("U", "soil patches + dry blade capsule union")
        return ("U", "soil base + blade capsule union")
    if family == "Rock":
        if "moss" in name_l or "moss" in desc:
            return ("U", "rock body + moss/lichen blob union")
        if "wet" in name_l or "wet" in desc:
            return ("U", "rock/gravel solids + wet crevice-film component")
        return ("I", "strata bands intersect fracture-cell rock blocks")
    if family == "Sand":
        return ("S", "continuous ripple/grain height field")
    if family == "Mud":
        if "rock" in name_l or "stone" in desc:
            return ("U", "mud plate solids + embedded rock union")
        return ("U", "cracked mud plate solids union + crack gaps")
    if family == "Gravel":
        if "wet" in name_l:
            return ("U", "pebble solids union + wet crevice-water component")
        if subtype == 1:
            return ("U", "angular gravel/pebble solids union + gaps")
        return ("U", "per-cell pebble solids union + gaps")
    if family == "Masonry":
        if "portuguese" in name_l:
            return ("U", "small mosaic tile solids union + joint grid")
        if "moss" in desc or "moss" in name_l:
            return ("U", "block/slab solids union + recessed joints/moss accent")
        return ("U", "block/slab solids union + recessed joints/chips")
    if family == "Tile":
        if "roof" in name_l or "shingle" in desc or "roof" in desc:
            if "curved" in desc or "barrel" in desc or "ribbed" in desc \
                    or "corrugated" in desc:
                return ("U", "overlapping/curved tile solids union + joints/channels")
            return ("U", "overlapping roof tile solids union + joints/overlaps")
        if "wood" in name_l:
            return ("U", "hex wood tile prisms union + grain")
        if "azulejo" in name_l:
            return ("U", "glazed tile solids union + joint grid + motif mask")
        return ("U", "tile solids union + grout/joint gaps")
    if family == "Wood":
        if "hex" in name_l or "tiles" in name_l:
            return ("U", "hex wood tile prisms union + grain")
        if "plank" in name_l or "floor" in name_l or "planks" in desc:
            if "knot" in desc:
                return ("U", "plank solids union + grain/knot boss accents")
            return ("U", "plank solids union + recessed seams")
        if "shingle" in desc:
            return ("U", "rounded shingle solids union + seams")
        return ("U", "plank/board solids union + grain accents")
    if family == "Bark":
        if "grey" in name_l or "cork" in desc or "knobbly" in desc:
            return ("U", "cork plate solids union + crack gaps")
        if "pine" in name_l or "plate" in desc or "layered" in desc:
            return ("U", "pine plate solids union + furrows")
        if "peel" in name_l or "peel" in desc:
            return ("U", "peeling plate/ridge capsules union + furrows")
        return ("U", "ridge capsules union + deep furrows")
    if family == "Metal":
        if "mesh" in name_l:
            return ("I", "plate intersect/carve through-hole lattice")
        if "pattern" in name_l:
            return ("U", "plate + hex-pattern bosses union")
        if "rivet" in desc or "wall" in name_l:
            return ("U", "wall panel solids union + rivet bosses")
        if "greeble" in name_l:
            return ("U", "panel + greeble bar/box solids union")
        if "armor" in name_l:
            return ("U", "armor plate solids union + seams/bosses")
        if "sci-fi" in name_l or "metal_plate" in name_l:
            return ("U", "metal plate solids union + seams/bolt bosses")
        return ("U", "plate solids union + seams/bosses")
    if family == "Coating":
        if "asphalt" in name_l:
            return ("S", "continuous micro-aggregate height/grain field")
        if "linoleum" in name_l:
            return ("S", "flat checker linoleum; height ~0, albedo pattern")
        return ("S", "continuous plaster/concrete microrelief field")
    if family == "Organic":
        if subtype in (5, 6):
            return ("I", "intersecting facet planes define crystal shards")
        if subtype == 4 or "lava" in name_l:
            return ("U", "crust plate solids union + glowing fissure accent")
        if subtype == 3 or "flesh" in name_l:
            return ("U", "fleshy maze ridges union + moist film mask")
        if subtype == 1 and "metal" in name_l:
            return ("U", "organic metal cell blobs union + pit accents")
        if subtype == 1:
            return ("U", "cellular ellipsoid blobs union")
        if subtype == 9:
            return ("U", "concentric ring/torus solids union + glow accent")
        if subtype == 2:
            return ("S", "continuous wavy maze height field")
        if "swirl" in desc or subtype == 0:
            return ("U", "organic swirl/maze ridge solids union")
        return ("U", "multi-component organic blob/ridge union")
    return ("U", "multi-component SDF union")


def build_composition_notes(pack: MaterialPack, albedo: dict[str, Any],
                            height: dict[str, Any], normal: dict[str, Any],
                            occlusion: dict[str, Any], roughness: dict[str, Any],
                            wetness: dict[str, Any]) -> list[str]:
    notes: list[str] = [pack.description]
    features: list[str] = []

    desc_l = pack.description.lower()
    if "moss" in desc_l or "lichen" in desc_l:
        features.append("moss/lichen accent")
    if "crack" in desc_l:
        features.append("crack network")
    if any(token in desc_l for token in ("glazed", "azulejo", "floral",
                                         "ornate", "checker", "painted",
                                         "motif")):
        features.append("painted/glazed colour motif")

    h_std = height["std"]
    h_grad = height["gradient_rms"]
    r_std = roughness["std"]
    r_mean = roughness["mean"]
    height_constant = h_std < 0.012 and h_grad < 2.0
    height_low = h_std < 0.03 and not height_constant

    if wetness["flag_visible_wet"]:
        features.append(f"WET TARGET {wetness['target']:.2f}: {wetness['note']}")
    elif wetness["is_non_water_fluid"]:
        features.append("molten fissure glow accent (non-water fluid)")
    elif wetness["is_frozen"]:
        features.append("dry frozen snow; no water film")
    elif wetness["category"] == "DAMP TRACE (not visible film)":
        features.append("damp trace only; no visible wet film")

    anomalies: list[str] = []
    if height_constant:
        anomalies.append(f"DEGEN height (sigma {h_std:.2f}, G {h_grad:.1f})")
    elif height_low:
        anomalies.append(f"low height relief (sigma {h_std:.2f})")
    if r_std < 0.015:
        anomalies.append(f"UNIFORM rough (mu {r_mean:.2f}, sigma {r_std:.2f})")
    if "specular map rather than roughness" in pack.readme_text.lower():
        anomalies.append("ROUGH derived from SPEC (README)")
    if normal["mean_tilt_deg"] < 1.0:
        anomalies.append("flat normal")
    if height["std"] < 0.03 and (normal["mean_tilt_deg"] > 10.0
                                 or normal["hf_detail_deg"] > 5.0):
        anomalies.append("normal carries relief absent from height")
    if (roughness["low_fraction_lt_0_35"] >= 0.5
            and not wetness["flag_visible_wet"]
            and not wetness["is_non_water_fluid"]):
        if wetness["category"] == "dry gloss lookalike":
            features.append("dry gloss lookalike (not wet)")
        elif r_std >= 0.015:
            features.append("low-rough gloss (not wet)")

    if occlusion["occluded_fraction_lt_0_7"] > 0.4:
        features.append("deep cavity/occlusion network")
    if "joint" in desc_l:
        features.append("recessed joints")

    if pack.name in CATALOG_MISMATCHES:
        anomalies.append(CATALOG_MISMATCHES[pack.name])

    # Keep notes compact but informative.
    text = notes[0]
    if features:
        text += "; " + ", ".join(features)
    if anomalies:
        text += "; " + "; ".join(anomalies)
    text = text.replace("|", "\\|")
    return [text]


# ---------------------------------------------------------------------------
# Core analysis
# ---------------------------------------------------------------------------

def analyse_pack(pack: MaterialPack, quick: bool) -> dict[str, Any]:
    base = REPO_ROOT / "assets" / "textures" / pack.name
    color = load_rgb(base / "COLOR.jpg", quick)
    height = load_red_channel(base / "HEIGHT.jpg", quick)
    normal = load_rgb(base / "NORMAL.jpg", quick)
    occlusion = load_red_channel(base / "OCC.jpg", quick)
    roughness = load_red_channel(base / "ROUGH.jpg", quick)

    albedo_s = albedo_stats(color, quick)
    height_s = height_stats(height)
    normal_s = normal_stats(normal)
    occ_s = occlusion_stats(occlusion)
    rough_s = roughness_stats(roughness, height, occlusion)
    wetness = derive_wetness(pack.name, pack.description, pack.family,
                             height_s, rough_s, occ_s)
    technique_code, technique_rationale = classify_technique(pack)

    record: dict[str, Any] = {
        "index": pack.index,
        "name": pack.name,
        "family": pack.family,
        "family_display": pack.family_display,
        "subtype": pack.subtype,
        "subtype_name": pack.subtype_name,
        "description": pack.description,
        "resolution": [int(color.shape[1]), int(color.shape[0])],
        "albedo": albedo_s,
        "height": height_s,
        "normal": normal_s,
        "occlusion": occ_s,
        "roughness": rough_s,
        "wetness": wetness,
        "technique_code": technique_code,
        "technique_rationale": technique_rationale,
    }
    record["composition_notes"] = build_composition_notes(
        pack, albedo_s, height_s, normal_s, occ_s, rough_s, wetness)[0]
    return record


def compute_anomalies(records: list[dict[str, Any]]) -> dict[str, list[str]]:
    anomalies: dict[str, list[str]] = {
        "height_constant": [],
        "height_low_relief": [],
        "rough_uniform": [],
        "rough_near_zero": [],
        "rough_near_one": [],
        "normal_flat": [],
        "normal_height_mismatch": [],
        "rough_from_spec": [],
        "catalogue_mismatch": [],
    }
    for rec in records:
        name = rec["name"]
        h = rec["height"]
        r = rec["roughness"]
        n = rec["normal"]
        if h["std"] < 0.012 and h["gradient_rms"] < 2.0:
            anomalies["height_constant"].append(name)
        elif h["std"] < 0.03:
            anomalies["height_low_relief"].append(name)
        if r["std"] < 0.015:
            anomalies["rough_uniform"].append(name)
        if r["mean"] < 0.03:
            anomalies["rough_near_zero"].append(name)
        if r["mean"] > 0.98:
            anomalies["rough_near_one"].append(name)
        if n["mean_tilt_deg"] < 1.0:
            anomalies["normal_flat"].append(name)
        if h["std"] < 0.03 and (n["mean_tilt_deg"] > 10.0
                                or n["hf_detail_deg"] > 5.0):
            anomalies["normal_height_mismatch"].append(name)
        readme = REPO_ROOT / "assets" / "textures" / name / "README.md"
        if readme.exists() and "specular map rather than roughness" in (
                readme.read_text(encoding="utf-8").lower()):
            anomalies["rough_from_spec"].append(name)
        if name in CATALOG_MISMATCHES:
            anomalies["catalogue_mismatch"].append(
                f"{name} ({CATALOG_MISMATCHES[name]})")
    return anomalies


def aggregate_global_stats(records: list[dict[str, Any]]) -> dict[str, Any]:
    metrics: dict[str, list[float]] = {
        "albedo_luminance_mean": [],
        "albedo_luminance_std": [],
        "albedo_contrast_p95_p5": [],
        "albedo_saturation_mean": [],
        "height_mean": [],
        "height_std": [],
        "height_robust_range": [],
        "height_gradient_rms": [],
        "normal_mean_tilt_deg": [],
        "normal_p95_tilt_deg": [],
        "normal_hf_detail_deg": [],
        "occlusion_mean": [],
        "occlusion_fraction_lt_0_7": [],
        "occlusion_cavity_strength": [],
        "roughness_mean": [],
        "roughness_std": [],
        "roughness_low_fraction": [],
        "roughness_high_fraction": [],
        "roughness_abs_corr_height": [],
        "wetness_data_score": [],
    }
    for rec in records:
        a = rec["albedo"]
        h = rec["height"]
        n = rec["normal"]
        o = rec["occlusion"]
        r = rec["roughness"]
        w = rec["wetness"]
        metrics["albedo_luminance_mean"].append(a["luminance_mean"])
        metrics["albedo_luminance_std"].append(a["luminance_std"])
        metrics["albedo_contrast_p95_p5"].append(a["contrast_p95_p5"])
        metrics["albedo_saturation_mean"].append(a["saturation_mean"])
        metrics["height_mean"].append(h["mean"])
        metrics["height_std"].append(h["std"])
        metrics["height_robust_range"].append(h["robust_range_p5_p95"])
        metrics["height_gradient_rms"].append(h["gradient_rms"])
        metrics["normal_mean_tilt_deg"].append(n["mean_tilt_deg"])
        metrics["normal_p95_tilt_deg"].append(n["p95_tilt_deg"])
        metrics["normal_hf_detail_deg"].append(n["hf_detail_deg"])
        metrics["occlusion_mean"].append(o["mean"])
        metrics["occlusion_fraction_lt_0_7"].append(o["occluded_fraction_lt_0_7"])
        metrics["occlusion_cavity_strength"].append(o["cavity_strength_1_minus_p5"])
        metrics["roughness_mean"].append(r["mean"])
        metrics["roughness_std"].append(r["std"])
        metrics["roughness_low_fraction"].append(r["low_fraction_lt_0_35"])
        metrics["roughness_high_fraction"].append(r["high_fraction_gt_0_75"])
        metrics["roughness_abs_corr_height"].append(abs(r["corr_height_roughness"]))
        metrics["wetness_data_score"].append(w["rough_data_score"])

    summary = {}
    for key, values in metrics.items():
        arr = np.asarray(values, dtype=np.float64)
        summary[key] = {
            "mean": float(arr.mean()),
            "median": float(np.median(arr)),
            "p5": float(np.percentile(arr, 5.0)),
            "p95": float(np.percentile(arr, 95.0)),
            "min": float(arr.min()),
            "max": float(arr.max()),
        }
    return summary


def aggregate_family_stats(records: list[dict[str, Any]],
                           family_order: list[str],
                           family_display: dict[str, str]) -> list[dict[str, Any]]:
    families = []
    for family in family_order:
        subset = [r for r in records if r["family"] == family]
        if not subset:
            continue
        tech_counts = {
            code: sum(1 for r in subset if r["technique_code"] == code)
            for code in ("U", "I", "S")
        }
        wet_flags = [r["name"] for r in subset if r["wetness"]["flag_visible_wet"]]
        families.append({
            "family": family,
            "display": family_display.get(family, family),
            "count": len(subset),
            "mean_height_std": float(np.mean([r["height"]["std"] for r in subset])),
            "mean_height_gradient": float(np.mean(
                [r["height"]["gradient_rms"] for r in subset])),
            "mean_normal_tilt": float(np.mean(
                [r["normal"]["mean_tilt_deg"] for r in subset])),
            "mean_roughness": float(np.mean(
                [r["roughness"]["mean"] for r in subset])),
            "mean_low_rough_fraction": float(np.mean(
                [r["roughness"]["low_fraction_lt_0_35"] for r in subset])),
            "wet_flags": wet_flags,
            "technique_mix": tech_counts,
        })
    return families


FAMILY_GUIDANCE = {
    "Ground": "Soil/dirt/snow are continuous height fields; leaf litter, stones, moss and roots need union components; wet ground adds an intersecting water-level/puddle mask + wet film.",
    "Grass": "Soil base + blade capsule union; source normal maps carry very strong blade micro-tilt (see Grass_001 65°) far beyond height-map slope, so keep anisotropic blade normals.",
    "Rock": "Fractured/strata rock needs intersecting strata/fracture constraints; moss and wet rock add union components; wet rock gets crevice-film treatment.",
    "Sand": "Surface-shift only: ripples and grain are continuous height/normal fields; no separate solids.",
    "Mud": "Union of cracked plate solids + embedded stones; Mud_001 is a wet plate-sheen target and its catalogue subtype (Dry Cracked Mud) conflicts with the source.",
    "Gravel": "Per-cell pebble/gravel solids union; wet pebbles add wet film + crevice water; dry low-rough maps on Pebbles_005/006 are gloss lookalikes, not water.",
    "Masonry": "Block/slab union + recessed joints/chips/moss; flat mosaic/travertine tiles are surface-shift only; several height maps are constant (Stone_Path_001/003) and must be authored from masks.",
    "Tile": "Roof/terracotta tiles need union solids + joints/overlaps; flat painted/glazed azulejo tiles are surface-shift only (except Azulejos_001 with real joint relief); glaze is dry, not wet.",
    "Wood": "Plank/board/hex-tile solids union + grain/knots; raw grain (Wood_015) is surface-shift only; Wood_007 needs plank joints despite its constant height map.",
    "Bark": "Ridge/plate capsules union + furrows; smooth fibrous Bark_004 is surface-shift only; several bark roughness maps are constant 0 or 1 and should be reviewed.",
    "Metal": "Plate/panel union + rivets/greeble/pattern bosses; plastic mesh is carved/intersected through-holes; very flat panel patterns are surface-shift only; metallic/glaze low-roughness is not water.",
    "Coating": "Surface-shift only for plaster/stucco/asphalt/linoleum; plaster roughness maps are near-constant zero (broken/low quality) and must not drive wetness.",
    "Organic": "Crystal shards use intersecting facet planes, diamond grid intersects crossed bands, weave/rings/lava/flesh use union components, wavy maze is surface-shift; only Alien_Flesh_002 gets a moist film and Lava_005 a non-water fluid accent.",
}


# ---------------------------------------------------------------------------
# Report rendering
# ---------------------------------------------------------------------------

def fmt_num(value: float, digits: int = 2) -> str:
    return f"{value:.{digits}f}"


def fmt_rgb(values: list[float]) -> str:
    return "/".join(f"{v:.3f}" for v in values)


def fmt_palette(palette: list[dict[str, Any]]) -> str:
    weights = [max(0, int(round(c["weight"] * 100.0))) for c in palette]
    if weights:
        weights[0] += 100 - sum(weights)
    return " · ".join(
        f"`{c['hex']}` {w}%" for c, w in zip(palette, weights))


def technique_label(code: str) -> str:
    return {"U": "Union", "I": "Intersect", "S": "Shift"}.get(code, code)


def render_report(records: list[dict[str, Any]], family_order: list[str],
                  family_display: dict[str, str], anomalies: dict[str, list[str]],
                  global_stats: dict[str, Any], family_stats: list[dict[str, Any]],
                  args: argparse.Namespace, total_packs: int) -> str:
    lines: list[str] = []
    lines.append("# Procedural Texture Analysis — All 113 Loaded Source Packs")
    lines.append("")
    lines.append("**Design input for refactoring `shaders/includes/procedural/ProceduralMaterial3D.glsl` and `src/geometry/procedural/ProceduralTextureSettings.cpp`.**")
    lines.append("This report is generated by `scripts/analyze_textures.py`; regenerate it from the repository root with:")
    lines.append("")
    lines.append("```bash")
    lines.append("python3 scripts/analyze_textures.py")
    lines.append("python3 scripts/analyze_textures.py --json logs/procedural_texture_analysis.json")
    lines.append("```")
    lines.append("")
    if args.limit is not None or len(records) != total_packs:
        lines.append(f"> **LIMITED RUN:** analysed {len(records)} of {total_packs} packs (`--limit {args.limit}`).")
        lines.append("")
    if args.quick:
        lines.append("> **QUICK MODE:** maps resized to <=512 px and reduced k-means iterations; use the default run for final numbers.")
        lines.append("")
    lines.append("The table below covers all loaded packs in exact `src/geometry/materials/SceneMaterialTable.cpp` order (base indices 0–112); `VisibilityTest` is excluded. Family/subtype labels are parsed from `src/geometry/procedural/ProceduralTextureCatalog.cpp` and `src/geometry/procedural/ProceduralTextureFamily.cpp`.")
    lines.append("")
    lines.append("**Technique legend:** `Union` = union of multi-component SDFs; `Intersect` = intersection of SDFs; `Shift` = surface-shift only. Each cell includes a short per-pack rationale.")
    lines.append("")
    lines.append("**Wetness legend:** `FLAG` marks every pack that should have visible water/puddles or wet film in its procedural counterpart. `WET FILM + CREVICE WATER`, `PUDDLES + WET FILM`, `WET FILM (plate sheen)`, `WET FILM (moist ridges)` are flagged targets; `LAVA FLUID (non-water)` and `SNOW (frozen, no film)` are non-water lookalikes; `DAMP TRACE` is below visible-film threshold; `dry gloss lookalike` is a dry glaze/polish or anomalous map excluded by token/evidence checks.")
    lines.append("")

    # Methodology
    lines.append("## 1. Methodology")
    lines.append("")
    lines.append("### Pack discovery and catalogue join")
    lines.append("")
    lines.append("- Parses the initializer of `sceneTextureTriples()` in `src/geometry/materials/SceneMaterialTable.cpp` in order, takes only distinct `assets/textures/<Pack>/COLOR.(jpg|png)` paths and excludes `VisibilityTest` (the optional `VULKAN_VISIBILITY_TEST` pack).")
    lines.append("- Parses the `kTable` order/name/family/subtype list in `src/geometry/procedural/ProceduralTextureCatalog.cpp`; family enum and display names come from `src/geometry/procedural/ProceduralTextureFamily.hpp`; subtype display names come from the `SubtypeTable` tables in `src/geometry/procedural/ProceduralTextureFamily.cpp`.")
    lines.append("- Reads the short material description from each pack's `README.md` for composition notes and checks its specular-map note.")
    lines.append(f"- Analysis resolution: native pixel resolution unless `--quick` is passed (quick limits maps to 512 px). Map channels follow the engine conventions: COLOR is sRGB converted to linear; HEIGHT/OCC/ROUGH are red-channel data; NORMAL RGB is decoded `rgb*2-1` and unit-normalised.")
    lines.append("")
    lines.append("### Per-map metrics")
    lines.append("")
    lines.append("| Map | Metric | Definition |")
    lines.append("|---|---|---|")
    lines.append("| Albedo | linear RGB mean / median | Per-channel mean and median after exact sRGB→linear EOTF; reported as `μ r/g/b · med r/g/b`. |")
    lines.append("| Albedo | luminance `Y` mean / std | `Y = 0.2126R + 0.7152G + 0.0722B` in linear RGB. |")
    lines.append("| Albedo | contrast `ΔY` | Linear luminance 95th − 5th percentile. |")
    lines.append("| Albedo | saturation / hue | Mean HSV saturation (`delta/max`) in sRGB; hue is a chroma-weighted circular mean and circular spread (marked `n/a` when mean saturation < 0.06). |")
    lines.append("| Albedo | dominant palette | Deterministic k-means++ with k=3 in linear RGB on ≤4096 sampled pixels, 12 iterations; centroids shown as sRGB hex swatches with assigned pixel-fraction weights. |")
    lines.append("| Height | mean, std, robust range | Red channel [0,1]; range = p95 − p5. |")
    lines.append("| Height | gradient energy `G` | `G = sqrt(mean((∂h/∂x·W)² + (∂h/∂y·H)²))` using periodic central differences; resolution-independent RMS tile slope (surface roughness). |")
    lines.append("| Normal | tilt / deviation | Decoded unit normal; tilt = `arccos(nz)` in degrees, mean and p95; `dev` = RMS of `(nx, ny)` tangent-plane deviation from flat. |")
    lines.append("| Normal | high-frequency detail `hf` | RMS of high-passed `(nx, ny)` after periodic 3×3 box blur, converted to degrees; captures micro-detail beyond low-frequency tilt. |")
    lines.append("| Occlusion | mean, occluded fraction, cavity strength | Red channel [0,1]; occluded = fraction `<0.7`; cavity strength = `1 − p5(OCC)` (deepest cavity darkness). |")
    lines.append("| Roughness | mean, std, low/high fraction | Red channel [0,1]; low = fraction `<0.35`; high = fraction `>0.75`. |")
    lines.append("| Roughness | height/roughness correlation | Pearson `r(h, r)` over a deterministic ≤512² spatial subsample; also reported roughness/occlusion `r(r, o)` for the wetness derivation. |")
    lines.append("")
    lines.append("### Derived wetness / water indicator")
    lines.append("")
    lines.append("Low roughness alone is ambiguous: glazed tile, painted azulejo, waxed wood, polished metal and even broken/constant plaster roughness maps all read as low roughness without being wet. The script therefore combines **name/README tokens** with **spatial data evidence**:")
    lines.append("")
    lines.append("- **Tokens:** `Wet`, `Water`, `Puddle`, `Slurry`, `River`, `Sea`, `Ocean` (strong); `Mud`, `Flesh` (damp/moist candidates); `Lava` (non-water fluid); `Snow`/`Ice` (frozen); plus README words `wet`, `standing water`, `puddle`, `slurry`, `damp`, `moist`.")
    lines.append("- **Data evidence:** `rough_score = clip((0.75 − r_mean)/0.65, 0, 1)`, `spatial = clip(0.5 + 0.35·r(h,r) + 0.15·r(r,o), 0, 1)`, `low = fraction(r<0.35)`, `data_score = rough_score·(0.35 + 0.65·spatial)·(0.5 + 0.5·low)`. Positive `r(h,r)` means low roughness at low height (pooling); positive `r(r,o)` means low roughness where OCC is low (occluded cavities). Uniform roughness maps (`σ<0.015`) are penalised because they carry no spatial wetness information. `combined_score = 0.60·token_weight + 0.40·data_score` is reported in the table/JSON, but the final category is token-gated so dry gloss does not become water.")
    lines.append("- **Visible wet flags:** `FLAG PUDDLES + WET FILM` for standing water in low basins (height/depression evidence); `FLAG WET FILM + CREVICE WATER` for wet solid surfaces with low-rough/occluded crevice alignment; `FLAG WET FILM` for damp plate/ridge sheen without puddles. Non-water `Lava` fluid is flagged separately as `LAVA FLUID (non-water)`; `Snow` is kept frozen/dry unless data + ice token strongly indicate melt film.")
    lines.append("")
    lines.append("### Suggested procedural technique")
    lines.append("")
    lines.append("- **Union (union of multi-component SDFs):** discrete or seedable solids/features joined with `min`/smooth-union (blocks, tiles, planks, pebbles, blades, leaf cards, bark ridges/plates, rivets/greebles, cells, mud plates, crust plates), plus separate accent/moss/wet-film masks.")
    lines.append("- **Intersect (intersection of SDFs):** the primary shape arises from intersecting/carving continuous constraints: strata bands ∩ fracture cells for layered/fractured rock, facet planes for crystals, water-level plane ∩ low terrain basins for puddles, plate ∩ through-hole lattice for mesh, crossed diagonal bands for a diamond grid.")
    lines.append("- **Shift (surface-shift only):** a continuous scalar height/normal field with no separable structural solids is sufficient: sand ripples, soil/snow, plaster/stucco/asphalt/linoleum, smooth fibrous bark, raw wood grain, flat painted/glazed azulejo tiles and low-relief panel patterns.")
    lines.append("")
    lines.append("Every table row records the primary recommendation; composition notes call out cases where an anomalous/degenerate source map (for example a constant height map on a discrete-slab floor) means the suggested structure should be authored rather than copied from the map.")
    lines.append("")

    # Global statistics
    lines.append("## 2. Global Statistics")
    lines.append("")
    lines.append(f"Analysed **{len(records)}** packs. Top-level distribution across packs (mean / median / p5–p95 / min–max):")
    lines.append("")
    lines.append("| Metric | Mean | Median | p5–p95 | Min–max |")
    lines.append("|---|---:|---:|---:|---:|")
    metric_labels = [
        ("albedo_luminance_mean", "Albedo linear luminance Y mean", 3),
        ("albedo_luminance_std", "Albedo linear luminance std", 3),
        ("albedo_contrast_p95_p5", "Albedo contrast ΔY (p95−p5)", 3),
        ("albedo_saturation_mean", "Albedo mean saturation", 2),
        ("height_mean", "Height mean", 2),
        ("height_std", "Height std (σ)", 3),
        ("height_robust_range", "Height robust range p5–p95", 3),
        ("height_gradient_rms", "Height gradient RMS G", 2),
        ("normal_mean_tilt_deg", "Normal mean tilt (°)", 2),
        ("normal_p95_tilt_deg", "Normal p95 tilt (°)", 2),
        ("normal_hf_detail_deg", "Normal HF detail (°)", 2),
        ("occlusion_mean", "Occlusion mean", 2),
        ("occlusion_fraction_lt_0_7", "Occluded fraction <0.7", 3),
        ("occlusion_cavity_strength", "Cavity strength 1−p5", 3),
        ("roughness_mean", "Roughness mean", 2),
        ("roughness_std", "Roughness std", 2),
        ("roughness_low_fraction", "Roughness low fraction <0.35", 3),
        ("roughness_high_fraction", "Roughness high fraction >0.75", 3),
        ("roughness_abs_corr_height", "|r(height, roughness)|", 2),
        ("wetness_data_score", "Wetness data evidence score", 3),
    ]
    for key, label, digits in metric_labels:
        s = global_stats[key]
        mean_s = f"{s['mean']:.{digits}f}"
        med_s = f"{s['median']:.{digits}f}"
        p5_s = f"{s['p5']:.{digits}f}–{s['p95']:.{digits}f}"
        minmax = f"{s['min']:.{digits}f}–{s['max']:.{digits}f}"
        lines.append(f"| {label} | {mean_s} | {med_s} | {p5_s} | {minmax} |")
    lines.append("")

    # Technique + wet summary
    tech_total = {c: sum(1 for r in records if r["technique_code"] == c)
                  for c in ("U", "I", "S")}
    wet_records = [r for r in records if r["wetness"]["flag_visible_wet"]]
    fluid_records = [r for r in records if r["wetness"]["is_non_water_fluid"]]
    frozen_records = [r for r in records if r["wetness"]["is_frozen"]]
    lookalikes = [r for r in records if r["wetness"]["category"] == "dry gloss lookalike"]
    lines.append("### Technique and wetness distribution")
    lines.append("")
    lines.append(f"- **Technique:** Union {tech_total['U']} · Intersect {tech_total['I']} · Surface-shift only {tech_total['S']}.")
    lines.append(f"- **Visible water/wet film flags:** {len(wet_records)} packs — " + ", ".join(
        f"`{r['name']}` ({r['wetness']['target']:.2f})" for r in wet_records) + ".")
    lines.append(f"- **Non-water fluid/frozen lookalikes:** " + ", ".join(
        [f"`{r['name']}` (lava fluid, target {r['wetness']['target']:.2f})" for r in fluid_records]
        + [f"`{r['name']}` (frozen snow, target {r['wetness']['target']:.2f})" for r in frozen_records]) + ".")
    lines.append(f"- **Dry low-rough gloss lookalikes (not wet):** {len(lookalikes)} packs (listed under data quality below).")
    lines.append("")
    if wet_records:
        lines.append("### Explicit wet/water targets")
        lines.append("")
        lines.append("| Base | Pack | Category | Target | Source evidence |")
        lines.append("|---:|---|---|---:|---|")
        for r in wet_records:
            w = r["wetness"]
            ev = (f"low-rough {r['roughness']['low_fraction_lt_0_35']*100:.0f}%, "
                  f"r(h,r) {r['roughness']['corr_height_roughness']:+.2f}, "
                  f"r(r,o) {r['roughness']['corr_roughness_occlusion']:+.2f}, "
                  f"h σ {r['height']['std']:.2f}; {w['note']}")
            lines.append(f"| {r['index']} | `{r['name']}` | **FLAG** {w['category']} | {w['target']:.2f} | {ev} |")
        lines.append("")
    lines.append("### Data quality and source-map anomalies")
    lines.append("")
    anomaly_titles = [
        ("height_constant", "Constant/near-constant height maps (relief must be authored or source is intentionally flat)"),
        ("height_low_relief", "Low height relief (σ < 0.03)"),
        ("rough_uniform", "Uniform roughness maps (σ < 0.015; cannot support spatial wetness)"),
        ("rough_near_zero", "Roughness mean < 0.03 (glossy/broken maps; dry lookalike risk)"),
        ("rough_near_one", "Roughness mean > 0.98 (flat rough saturation)"),
        ("normal_flat", "Flat normal maps (mean tilt < 1°)"),
        ("normal_height_mismatch", "Normal carries relief while height is nearly flat"),
        ("rough_from_spec", "Packs whose README says ROUGH is derived from a source SPEC map"),
        ("catalogue_mismatch", "Catalogue family/subtype vs source description mismatches"),
    ]
    for key, title in anomaly_titles:
        names = anomalies.get(key, [])
        if names:
            lines.append(f"- **{title} ({len(names)}):** " + ", ".join(
                f"`{n}`" if "(" not in n else f"`{n.split(' (')[0]}` ({n.split(' (', 1)[1]}" for n in names) + ".")
    lines.append("")
    lines.append("> **Roughness convention warning:** the source roughness maps are not consistent across packs: many are uniform or extreme (e.g. `Plaster_001`/`Plaster_Rough_001`/`Plaster_002` ~0.00, `Bark_005`/`Wall_Stone_027`/`Stylized_Roof_Tiles_002` 1.00, `Sand_007` ~0.48 uniform), and some glossy-looking surfaces read high while rough materials read low. Do not use `low_fraction` alone as wetness; use the token-gated indicator above and review/invert or repaint maps per pack when refactoring `ProceduralTextureSettings.cpp`.")
    dry_low_rough = [r for r in records if not r["wetness"]["flag_visible_wet"]
                     and not r["wetness"]["is_non_water_fluid"]
                     and not r["wetness"]["is_frozen"]
                     and not r["wetness"]["category"].startswith("DAMP TRACE")
                     and (r["roughness"]["low_fraction_lt_0_35"] >= 0.5
                          or r["roughness"]["mean"] < 0.30)]
    if dry_low_rough:
        lines.append("")
        lines.append(f"**Dry low-roughness lookalikes excluded from wetness ({len(dry_low_rough)}):** "
                     + ", ".join(f"`{r['name']}`" for r in dry_low_rough)
                     + ". These read low roughness but are glaze, polish, painted/glazed tile, plaster/stucco, dry bark/rock/pebble maps or uniform/broken roughness maps; only the token-gated packs above receive a visible water/wet-film target.")
    lines.append("")
    lines.append("")

    # Family summaries
    lines.append("## 3. Per-Family Summary and Technique Guidance")
    lines.append("")
    lines.append("| Family | Packs | Mean H σ / G | Mean tilt° | Rough μ / low% | Wet flags | Technique U/I/S | Refactor guidance |")
    lines.append("|---|---:|---:|---:|---:|---|---:|---|")
    for fam in family_stats:
        mix = fam["technique_mix"]
        guidance = FAMILY_GUIDANCE.get(fam["family"], "")
        wet = ", ".join(f"`{n}`" for n in fam["wet_flags"]) or "—"
        lines.append(
            f"| {fam['display']} | {fam['count']} | "
            f"{fam['mean_height_std']:.2f} / {fam['mean_height_gradient']:.1f} | "
            f"{fam['mean_normal_tilt']:.1f} | "
            f"{fam['mean_roughness']:.2f} / {fam['mean_low_rough_fraction']*100:.0f}% | "
            f"{wet} | {mix['U']}/{mix['I']}/{mix['S']} | {guidance} |")
    lines.append("")

    # Complete table
    lines.append("## 4. Complete Pack Table (113 Loaded Source Packs)")
    lines.append("")
    lines.append("Column shorthand: **Albedo** = linear RGB mean `μ` / median `med`, linear luminance `Y μ±σ`, mean HSV saturation `sat`, chroma-weighted hue `H` (mean ± circular spread; `n/a` when achromatic), contrast `ΔY` = p95−p5. **Height** = `μ±σ`, robust `p5–p95`, gradient RMS `G`. **Normal** = mean tilt / p95 tilt, `dev` = RMS tangent-plane deviation from flat, `hf` = high-frequency detail degrees. **Occl** = mean, fraction `<0.7`, cavity `1−p5`. **Rough** = `μ±σ`, low `<0.35` / high `>0.75` fractions, `r_h` = corr(height,rough), `r_o` = corr(rough,occ). Palette = 3 linear-RGB k-means centroids shown as sRGB hex with pixel weights. **Technique** uses `Union` / `Intersect` / `Shift` and a short rationale. **Wet** = target + category (`FLAG` = visible water/wet film; `fluid` = lava non-water; `frozen` = snow; `damp` = trace; `dry` / `dry gloss` = no wetness target).")
    lines.append("")
    header = ("| # | Pack | Family / Subtype | Albedo (lin RGB μ; med; Y; sat/H; ΔY) | "
              "Height (μ±σ; p5–p95; G) | Normal (tilt μ/p95; dev; hf) | "
              "Occl (μ; <0.7; cav) | Rough (μ±σ; lo/hi; r_h, r_o) | "
              "Palette (k=3) | Technique — rationale | Wetness target | Composition notes |")
    lines.append(header)
    lines.append("|---:|---|---|---|---|---|---|---|---|---|---|---|---|")
    for r in records:
        a = r["albedo"]
        h = r["height"]
        n = r["normal"]
        o = r["occlusion"]
        rg = r["roughness"]
        w = r["wetness"]
        hue = (f"{a['hue_mean_deg']:.0f}°±{a['hue_spread_deg']:.0f}°"
               if a["hue_reliable"] else "n/a")
        albedo_cell = (
            f"μ {fmt_rgb(a['mean_linear_rgb'])} · med {fmt_rgb(a['median_linear_rgb'])} · "
            f"Y {a['luminance_mean']:.3f}±{a['luminance_std']:.3f} · "
            f"sat {a['saturation_mean']:.2f} · H {hue} · ΔY {a['contrast_p95_p5']:.3f}")
        height_cell = (
            f"{h['mean']:.2f}±{h['std']:.2f} · "
            f"p5–p95 {h['p5']:.2f}–{h['p95']:.2f} · G {h['gradient_rms']:.1f}")
        normal_cell = (
            f"{n['mean_tilt_deg']:.1f}°/{n['p95_tilt_deg']:.1f}° · "
            f"dev {n['flat_deviation_rms_xy']:.2f} · hf {n['hf_detail_deg']:.1f}°")
        occ_cell = (
            f"{o['mean']:.2f} · {o['occluded_fraction_lt_0_7']*100:.1f}% · "
            f"{o['cavity_strength_1_minus_p5']:.2f}")
        rough_cell = (
            f"{rg['mean']:.2f}±{rg['std']:.2f} · "
            f"lo {rg['low_fraction_lt_0_35']*100:.0f}% / hi {rg['high_fraction_gt_0_75']*100:.0f}% · "
            f"r_h {rg['corr_height_roughness']:+.2f}, r_o {rg['corr_roughness_occlusion']:+.2f}")
        palette_cell = fmt_palette(a["palette"])
        tech_cell = f"{technique_label(r['technique_code'])} — {r['technique_rationale']}"
        if w["flag_visible_wet"]:
            wet_cell = f"**FLAG** {w['category']} · {w['target']:.2f}"
        elif w["is_non_water_fluid"]:
            wet_cell = f"fluid {w['category']} · {w['target']:.2f} (non-water)"
        elif w["is_frozen"]:
            wet_cell = f"frozen {w['category']} · {w['target']:.2f}"
        elif w["category"] == "DAMP TRACE (not visible film)":
            wet_cell = f"damp trace · {w['target']:.2f}"
        elif w["category"] == "dry gloss lookalike":
            wet_cell = "dry gloss (not wet) · 0.00"
        else:
            wet_cell = "dry · 0.00"
        family_cell = f"{r['family_display']} :: {r['subtype_name']}"
        lines.append(
            f"| {r['index']} | `{r['name']}` | {family_cell} | {albedo_cell} | "
            f"{height_cell} | {normal_cell} | {occ_cell} | {rough_cell} | "
            f"{palette_cell} | {tech_cell} | {wet_cell} | {r['composition_notes']} |")
    lines.append("")

    # Refactor notes
    shift_count = sum(1 for r in records if r["technique_code"] == "S")
    union_count = sum(1 for r in records if r["technique_code"] == "U")
    intersect_count = sum(1 for r in records if r["technique_code"] == "I")
    wet_names = ", ".join(f"`{r['name']}`" for r in wet_records) or "none"
    const_height = len(anomalies.get("height_constant", []))
    low_height = len(anomalies.get("height_low_relief", []))
    uniform_rough = len(anomalies.get("rough_uniform", []))
    mismatch_names = ", ".join(
        f"`{n.split(' (')[0]}`" for n in anomalies.get("catalogue_mismatch", [])) or "none"
    lines.append("## 5. Refactor Inputs for `ProceduralMaterial3D.glsl` and `ProceduralTextureSettings.cpp`")
    lines.append("")
    lines.append(f"1. **Technique split:** drive the shader by the per-pack technique class: {union_count} `Union` packs need discrete multi-component SDFs (and per-component masks/fractions); {intersect_count} `Intersect` packs need meaningful boolean intersections (strata/fracture cells, facet planes, puddle water level, carved mesh holes, crossed bands) instead of only `min()` unions; {shift_count} `Shift` packs can bypass heavy CSG and use continuous height/normal/color masks, saving march cost on flat/continuous materials.")
    lines.append(f"2. **Wetness is not roughness:** only {len(wet_records)} packs are flagged visible wet ({wet_names}); `Lava_005` is a non-water fissure fluid and `Snow_001` is frozen/dry. Gate wetness in `ProceduralTextureSettings.cpp` by material tokens/description + spatial evidence, never by `roughness < 0.35` alone, and add a distinct puddle water-plane/film mask rather than folding water into generic glossy roughness. `Mud_001` inherits subtype 1 `Dry Cracked Mud` (wetness 0) from the catalogue; this conflicts with its wet source and should be retargeted or overridden.")
    lines.append(f"3. **Data-driven settings:** the tables' palettes, height σ/range/G, normal tilt/hf, occlusion cavity and roughness fractions give direct calibration targets for colour roles, pattern scale/relief, normal strength, AO/cavity and roughness. Note that many source height/normal/roughness maps are inconsistent or degenerate: {const_height + low_height} height maps have σ<0.03 ({const_height} constant), {uniform_rough} roughness maps are uniform (σ<0.015), and several normals carry much stronger micro-tilt than the height field (e.g. `Grass_001`, `Plaster_Rough_001`, `Abstract_005`). The refactor should treat out-of-family anomalies as authoring hints, not literal ground truth.")
    lines.append(f"4. **Catalogue audit:** subtype mismatches called out in composition notes ({mismatch_names}) should be resolved before per-subtype templates are expanded; `ProceduralTextureFamily.cpp` subtype tables currently drive the generic recipes in `ProceduralMaterial3D.glsl`.")
    lines.append("")
    return "\n".join(lines)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main() -> int:
    parser = argparse.ArgumentParser(
        description="Analyse all loaded source texture packs and write the report.",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter)
    parser.add_argument("--report", default=str(DEFAULT_REPORT),
                        help="Markdown report output path (relative paths resolve against repo root)")
    parser.add_argument("--json", dest="json_path", nargs="?", const=str(DEFAULT_JSON),
                        default=None,
                        help="Optional JSON output path (no value -> logs/procedural_texture_analysis.json)")
    parser.add_argument("--limit", type=int, default=None,
                        help="Analyse only the first N packs (default: all)")
    parser.add_argument("--quick", action="store_true",
                        help="Faster lower-resolution pass (512 px cap, reduced k-means)")
    args = parser.parse_args()

    def resolve_path(value: str) -> Path:
        path = Path(value).expanduser()
        return path if path.is_absolute() else REPO_ROOT / path

    family_order, family_display, _ = parse_family_metadata()
    packs = load_packs()
    total_packs = len(packs)
    if args.limit is not None:
        if args.limit <= 0:
            parser.error("--limit must be positive")
        packs = packs[:args.limit]

    records: list[dict[str, Any]] = []
    for pack in packs:
        record = analyse_pack(pack, args.quick)
        records.append(record)
        if (pack.index + 1) % 10 == 0 or pack.index == packs[-1].index:
            print(f"analysed {len(records)}/{len(packs)} packs "
                  f"(last: {pack.name})", flush=True)

    anomalies = compute_anomalies(records)
    global_stats = aggregate_global_stats(records)
    family_stats = aggregate_family_stats(records, family_order, family_display)
    report_text = render_report(records, family_order, family_display, anomalies,
                                global_stats, family_stats, args, total_packs)

    report_path = resolve_path(args.report)
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(report_text, encoding="utf-8")
    print(f"wrote report: {report_path}")

    if args.json_path is not None:
        json_path = resolve_path(args.json_path)
        json_path.parent.mkdir(parents=True, exist_ok=True)
        payload = {
            "meta": {
                "pack_count": len(records),
                "total_packs": total_packs,
                "limit": args.limit,
                "quick": args.quick,
                "order_source": "src/geometry/materials/SceneMaterialTable.cpp",
                "family_source": "src/geometry/procedural/ProceduralTextureFamily.cpp",
                "catalog_source": "src/geometry/procedural/ProceduralTextureCatalog.cpp",
                "report": str(report_path),
            },
            "global_stats": global_stats,
            "families": family_stats,
            "anomalies": anomalies,
            "packs": records,
        }
        json_path.write_text(json.dumps(payload, indent=2), encoding="utf-8")
        print(f"wrote JSON:   {json_path}")

    wet_flags = [r["name"] for r in records if r["wetness"]["flag_visible_wet"]]
    print(f"techniques: Union={sum(r['technique_code']=='U' for r in records)}, "
          f"Intersect={sum(r['technique_code']=='I' for r in records)}, "
          f"Shift={sum(r['technique_code']=='S' for r in records)}")
    print(f"visible wet flags ({len(wet_flags)}): {', '.join(wet_flags)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
