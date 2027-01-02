#!/usr/bin/env python3
"""Generate Task 04 animation contact sheets and temporal motion metrics from
the committed genuine Maximum captures (metadata + JPEGs). No images are
fabricated; contact sheets are resized grids of committed frames."""
from __future__ import annotations
import hashlib
import json
import time
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "docs/reports/wildlife_anatomy_biomechanics_task04_assets"
META = ASSETS / "metadata"
SHEETS = ASSETS / "contact_sheets"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def label(draw, xy, text):
    draw.rectangle([xy[0], xy[1], xy[0] + len(text) * 6 + 6, xy[1] + 14],
                   fill=(20, 20, 20))
    draw.text((xy[0] + 3, xy[1] + 2), text, fill=(240, 240, 240))


def make_sheet(files_and_labels, cols, cell_w=320, cell_h=180):
    rows = (len(files_and_labels) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    for i, (path, text) in enumerate(files_and_labels):
        if not path.exists():
            continue
        with Image.open(path) as im:
            thumb = im.convert("RGB").resize((cell_w, cell_h))
        x = (i % cols) * cell_w
        y = (i // cols) * cell_h
        sheet.paste(thumb, (x, y))
        label(draw, (x + 2, y + 2), text)
    return sheet


def main():
    anim = json.loads((META / "animation_metadata.json").read_text())
    temporal = json.loads((META / "temporal_animation_manifest.json").read_text())
    SHEETS.mkdir(parents=True, exist_ok=True)
    metrics = {
        "schema": "wildlife-anatomy-biomechanics-task04-animation-analysis-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "temporalSequences": [],
        "stills": {},
        "visualInspectionChecklist": [
            "foot sliding / stance stability",
            "limb or head/ear/muzzle detachment",
            "joint rotation discontinuity or snapping",
            "tail/head/wing-root separation",
            "abrupt transitions between frames",
            "limb-torso interpenetration",
            "frozen appendages (no phase change)",
            "coherent complete cycle motion",
        ],
    }
    # Temporal sheets + metrics.
    for grp in temporal.get("sequences", []):
        sid = grp["sequenceId"]
        frames = grp.get("frames", [])
        entries = []
        for idx, fr in enumerate(frames):
            p = ROOT / fr["committedFile"]
            entries.append((p, f"{sid} {fr['frameIndex']}/{fr['frameCount']}"))
        sheet = make_sheet(entries, 4)
        sheet_path = SHEETS / f"temporal__{sid}.jpg"
        sheet.save(sheet_path, quality=90, optimize=True)
        seq_metric = {
            "sequenceId": sid,
            "species": grp["sequence"]["species"],
            "gait": grp["sequence"]["gait"],
            "frameCount": len(frames),
            "committedContactSheet": str(sheet_path.relative_to(ROOT)),
            "contactSheetSha256": sha256(sheet_path),
            "uniqueFrameHashes": len({f["jpgSha256"] for f in frames}),
            "frameDiffs": [],
        }
        imgs = []
        for fr in frames:
            p = ROOT / fr["committedFile"]
            with Image.open(p) as im:
                imgs.append(im.convert("RGB").resize((640, 360)))
        for i in range(len(imgs) - 1):
            diff = ImageChops.difference(imgs[i], imgs[i + 1])
            stat = ImageStat.Stat(diff)
            mae = sum(stat.mean) / 3.0
            gray = diff.convert("L")
            hist = gray.histogram()
            changed = sum(hist[8:]) / max(1, gray.width * gray.height)
            seq_metric["frameDiffs"].append({
                "pair": [i, i + 1],
                "meanAbsDiff": round(mae, 4),
                "changedPixelFraction": round(changed, 5),
            })
        # wrap pair last -> first
        if len(imgs) > 2:
            diff = ImageChops.difference(imgs[-1], imgs[0])
            stat = ImageStat.Stat(diff)
            seq_metric["frameDiffs"].append({
                "pair": [len(imgs) - 1, 0],
                "meanAbsDiff": round(sum(stat.mean) / 3.0, 4),
                "changedPixelFraction": round(
                    sum(diff.convert("L").histogram()[8:]) /
                    max(1, diff.width * diff.height), 5),
            })
        metrics["temporalSequences"].append(seq_metric)
    # Per-species still sheets and uniqueness.
    species_order = anim.get("cameraConfig", "")
    still_by_species = {}
    for rec in anim.get("stills", []):
        still_by_species.setdefault(rec["species"], []).append(rec)
    for sid in sorted(still_by_species.keys()):
        recs = sorted(still_by_species[sid], key=lambda r: r["name"])
        entries = [(ROOT / r["committedFile"], r["name"]) for r in recs]
        sheet = make_sheet(entries, 4)
        sp = SHEETS / f"stills__{sid}.jpg"
        sheet.save(sp, quality=90, optimize=True)
        metrics["stills"][sid] = {
            "count": len(recs),
            "uniqueHashes": len({r["jpgSha256"] for r in recs}),
            "views": [r["name"] for r in recs],
            "committedContactSheet": str(sp.relative_to(ROOT)),
            "contactSheetSha256": sha256(sp),
        }
    (META / "animation_analysis.json").write_text(
        json.dumps(metrics, indent=2) + "\n")
    print(json.dumps({
        "temporalSequences": len(metrics["temporalSequences"]),
        "stillSpecies": len(metrics["stills"]),
        "contactSheets": len(list(SHEETS.glob("*.jpg"))),
    }, indent=2))


if __name__ == "__main__":
    main()
