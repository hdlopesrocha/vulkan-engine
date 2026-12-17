#!/usr/bin/env python3
"""Generate services/ProceduralTextureSourceMetrics.cpp from the audited
per-pack analysis report (docs/procedural_texture_analysis.md) and the pack
descriptions in assets/textures/README.md.

The generated table is the CPU authoring/validation source for the Procedural
SDF Texture Studio: every one of the 113 packs keeps its identifier, measured
albedo/height/normal/occlusion/roughness data, anomaly flags, wetness target and
reference-map layout. It contains no pixels and is never evaluated on the CPU
at render time; GPU shaders consume the packed SDF graph definitions instead.
"""
from __future__ import annotations

import math
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ANALYSIS = ROOT / "docs" / "procedural_texture_analysis.md"
README = ROOT / "assets" / "textures" / "README.md"
CATALOG = ROOT / "services" / "ProceduralTextureCatalog.cpp"
OUT = ROOT / "services" / "ProceduralTextureSourceMetrics.cpp"


def strip_md(s: str) -> str:
    return s.replace("`", "").replace("**", "").strip()


def num(pattern: str, text: str, default: float = 0.0) -> float:
    m = re.search(pattern, text)
    if not m:
        return default
    return float(m.group(1))


def vec3_from_slash(text: str) -> tuple[float, float, float]:
    m = re.search(r"([0-9.]+)/([0-9.]+)/([0-9.]+)", text)
    if not m:
        return (0.0, 0.0, 0.0)
    return tuple(float(m.group(i)) for i in (1, 2, 3))


def srgb_to_linear(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_to_linear(h: str) -> tuple[float, float, float]:
    h = h.lstrip("#")
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def flag_names_from_sections(text: str) -> dict[str, set[str]]:
    """Extract anomaly/category lists from section 2 bullet lists."""
    out: dict[str, set[str]] = {}
    patterns = {
        "CONSTANT_HEIGHT": r"Constant/near-constant height maps[^(]*\([^)]*\).*",
        "LOW_HEIGHT": r"Low height relief[^(]*\([^)]*\).*",
        "UNIFORM_ROUGH": r"Uniform roughness maps[^(]*\([^)]*\).*",
        "ZERO_ROUGH": r"Roughness mean < 0\.03.*",
        "ONE_ROUGH": r"Roughness mean > 0\.98.*",
        "FLAT_NORMAL": r"Flat normal maps[^(]*\([^)]*\).*",
        "NORMAL_RELIEF": r"Normal carries relief[^(]*\([^)]*\).*",
        "SPEC_ROUGH": r"Packs whose README says ROUGH is derived.*",
        "CATALOG_MISMATCH": r"Catalogue family/subtype vs source description mismatches[^(]*\([^)]*\).*",
    }
    # These lists are prose bullets, easier to collect explicit pack names
    # near the end of the relevant bullet by scanning lines in section 2.
    sec = text.split("## 2. Global Statistics", 1)[1].split("## 3.", 1)[0]
    lines = sec.splitlines()
    for key, pat in patterns.items():
        names: set[str] = set()
        for line in lines:
            if re.search(pat, line):
                names |= set(re.findall(r"`([^`]+)`", line))
        out[key] = names
    dry = set()
    for line in lines:
        if "Dry low-roughness lookalikes excluded" in line:
            dry |= set(re.findall(r"`([^`]+)`", line))
    out["DRY_GLOSS"] = dry
    return out


def main() -> int:
    text = ANALYSIS.read_text()
    readme = README.read_text()

    descriptions: dict[str, str] = {}
    for line in readme.splitlines():
        m = re.match(r"\|\s*`([^`]+)`\s*\|\s*\d+\s*\|\s*(.+?)\s*\|", line)
        if m:
            descriptions[m.group(1)] = m.group(2).strip()

    anomalies = flag_names_from_sections(text)

    rows = []
    for line in text.splitlines():
        if re.match(r"\|\s*\d+\s*\|", line):
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if len(cells) == 12:
                rows.append(cells)
    if len(rows) != 113:
        print(f"expected 113 rows, parsed {len(rows)}", file=sys.stderr)
        return 1

    catalog_names = re.findall(r'\{"([^"]+)",\s*F::', CATALOG.read_text())
    if len(catalog_names) != 113:
        print(f"expected 113 catalogue names, got {len(catalog_names)}", file=sys.stderr)
        return 1

    entries = []
    for idx, r in enumerate(rows):
        rid = int(r[0])
        name = strip_md(r[1])
        if rid != idx or name != catalog_names[idx]:
            print(f"catalogue mismatch at {idx}: row={rid}:{name} catalog={catalog_names[idx]}",
                  file=sys.stderr)
            return 1
        family_subtype = strip_md(r[2])
        albedo = r[3]
        height = r[4]
        normal = r[5]
        occ = r[6]
        rough = r[7]
        palette = r[8]
        tech = strip_md(r[9])
        wet = strip_md(r[10])
        notes = strip_md(r[11])

        albedo_mean = vec3_from_slash(albedo.split("med")[0])
        albedo_median = vec3_from_slash(albedo.split("med", 1)[1]) if "med" in albedo else albedo_mean
        pal_hex = re.findall(r"#([0-9a-fA-F]{6})", palette)
        pal_weights = [float(x) for x in re.findall(r"(\d+)%", palette)]
        pal_lin = [hex_to_linear(h) for h in (pal_hex + ["000000"] * 3)[:3]]
        pal_w = (pal_weights + [0.0, 0.0, 0.0])[:3]

        tech_code = "0"
        if tech.startswith("Intersect"):
            tech_code = "1"
        elif tech.startswith("Shift"):
            tech_code = "2"

        flags = []
        if name in anomalies["CONSTANT_HEIGHT"]:
            flags.append("ConstantHeight")
        if name in anomalies["LOW_HEIGHT"]:
            flags.append("LowHeightRelief")
        if name in anomalies["UNIFORM_ROUGH"]:
            flags.append("UniformRoughness")
        if name in anomalies["ZERO_ROUGH"]:
            flags.append("NearZeroRoughness")
        if name in anomalies["ONE_ROUGH"]:
            flags.append("NearOneRoughness")
        if name in anomalies["FLAT_NORMAL"]:
            flags.append("FlatNormal")
        if name in anomalies["NORMAL_RELIEF"]:
            flags.append("NormalCarriesRelief")
        if name in anomalies["SPEC_ROUGH"]:
            flags.append("SpecDerivedRoughness")
        if name in anomalies["CATALOG_MISMATCH"]:
            flags.append("CatalogMismatch")
        if name in anomalies["DRY_GLOSS"]:
            flags.append("DryGlossLookalike")
        if "FLAG" in wet:
            flags.append("WetTarget")
            if "PUDDLES" in wet:
                flags.append("PuddleTarget")
            if "CREVICE" in wet:
                flags.append("CreviceWaterTarget")
        if "LAVA" in wet:
            flags.append("NonWaterFluid")
        if "SNOW" in wet:
            flags.append("FrozenSnow")
        if wet.startswith("damp"):
            flags.append("DampTrace")

        wet_target = num(r"·\s*([0-9.]+)", wet)
        wet_category = wet.split("·")[0].strip()

        def cstr(s: str) -> str:
            s = s.replace("\\", "\\\\").replace('"', '\\"')
            # Keep source ASCII-safe where possible; C++ accepts UTF-8.
            return '"' + s + '"'

        pal_vecs = ", ".join(
            f"glm::vec3({c[0]:.4f}f, {c[1]:.4f}f, {c[2]:.4f}f)" for c in pal_lin)
        pal_wts = ", ".join(f"{w:.1f}f" for w in pal_w)
        palette_cpp = ("std::array<glm::vec3, 3>{{" + pal_vecs +
                       "}}, std::array<float, 3>{{" + pal_wts + "}},")
        entries.append(f"""    {{ // {idx}: {name}
        {cstr(name)}, {cstr(descriptions.get(name, notes))}, {cstr(family_subtype)},
        glm::vec3({albedo_mean[0]:.4f}f, {albedo_mean[1]:.4f}f, {albedo_mean[2]:.4f}f),
        glm::vec3({albedo_median[0]:.4f}f, {albedo_median[1]:.4f}f, {albedo_median[2]:.4f}f),
        {palette_cpp}
        {num(r"Y ([0-9.]+)", albedo):.4f}f, {num(r"Y [0-9.]+±([0-9.]+)", albedo):.4f}f,
        {num(r"ΔY ([0-9.]+)", albedo):.4f}f, {num(r"sat ([0-9.]+)", albedo):.4f}f,
        {num(r"H ([0-9.]+)°", albedo):.1f}f, {num(r"H [0-9.]+°±([0-9.]+)°", albedo):.1f}f,
        {num(r"^([0-9.]+)±", height):.4f}f, {num(r"±([0-9.]+)", height):.4f}f,
        {num(r"p5–p95 ([0-9.]+)", height):.4f}f, {num(r"p5–p95 [0-9.]+–([0-9.]+)", height):.4f}f,
        {num(r"G ([0-9.]+)", height):.3f}f,
        {num(r"^([0-9.]+)°", normal):.2f}f, {num(r"^[0-9.]+°/([0-9.]+)°", normal):.2f}f,
        {num(r"dev ([0-9.]+)", normal):.4f}f, {num(r"hf ([0-9.]+)°", normal):.2f}f,
        {num(r"^([0-9.]+)", occ):.4f}f, {num(r"· ([0-9.]+)%", occ) / 100.0:.4f}f,
        {num(r"cav ([0-9.]+)", occ):.4f}f,
        {num(r"^([0-9.]+)±", rough):.4f}f, {num(r"±([0-9.]+)", rough):.4f}f,
        {num(r"lo ([0-9.]+)%", rough) / 100.0:.4f}f, {num(r"hi ([0-9.]+)%", rough) / 100.0:.4f}f,
        {num(r"r_h ([+-]?[0-9.]+)", rough):.4f}f, {num(r"r_o ([+-]?[0-9.]+)", rough):.4f}f,
        static_cast<ProceduralCompositionTechnique>({tech_code}),
        {wet_target:.3f}f,
        static_cast<ProceduralTextureSourceFlag>({" | ".join("ProceduralTextureSourceFlag::" + f for f in flags) if flags else "0"}),
        {cstr(wet_category)}, {cstr(tech)}, {cstr(notes)},
    }},""")

    out = f"""#include "ProceduralTextureSourceMetrics.hpp"

#include <array>

// Generated by scripts/generate_procedural_source_metrics.py from
// docs/procedural_texture_analysis.md and assets/textures/README.md.
// Do not hand-edit numeric measurements; regenerate after re-running
// scripts/analyze_textures.py and updating the report.

namespace {{

const std::array<ProceduralTextureSourceMetrics, kProceduralTextureBaseCount>
    kMetrics = {{{{
{chr(10).join(entries)}
}}}};

}}  // namespace

const ProceduralTextureSourceMetrics& proceduralTextureSourceMetrics(
    uint32_t baseIndex) {{
    static const ProceduralTextureSourceMetrics fallback{{}};
    if (baseIndex >= kMetrics.size()) return fallback;
    return kMetrics[baseIndex];
}}

const char* proceduralTextureAnomalyName(ProceduralTextureSourceFlag flag) {{
    switch (flag) {{
        case ProceduralTextureSourceFlag::ConstantHeight: return "constant/near-constant height";
        case ProceduralTextureSourceFlag::LowHeightRelief: return "low height relief";
        case ProceduralTextureSourceFlag::UniformRoughness: return "uniform roughness";
        case ProceduralTextureSourceFlag::NearZeroRoughness: return "near-zero roughness";
        case ProceduralTextureSourceFlag::NearOneRoughness: return "near-one roughness";
        case ProceduralTextureSourceFlag::FlatNormal: return "flat normal";
        case ProceduralTextureSourceFlag::NormalCarriesRelief: return "normal carries relief with flat height";
        case ProceduralTextureSourceFlag::SpecDerivedRoughness: return "roughness derived from SPEC";
        case ProceduralTextureSourceFlag::CatalogMismatch: return "catalogue mismatch";
        case ProceduralTextureSourceFlag::DryGlossLookalike: return "dry gloss lookalike";
        case ProceduralTextureSourceFlag::WetTarget: return "visible wet target";
        case ProceduralTextureSourceFlag::PuddleTarget: return "standing puddles target";
        case ProceduralTextureSourceFlag::CreviceWaterTarget: return "crevice water target";
        case ProceduralTextureSourceFlag::NonWaterFluid: return "non-water fluid";
        case ProceduralTextureSourceFlag::FrozenSnow: return "frozen snow";
        case ProceduralTextureSourceFlag::DampTrace: return "damp trace";
        default: return "none";
    }}
}}
"""
    OUT.write_text(out)
    print(f"wrote {OUT.relative_to(ROOT)} ({len(entries)} entries)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
