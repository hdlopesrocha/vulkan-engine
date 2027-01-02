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


def motion_crop_sheet(files_and_labels, cols=4, cell_w=320, cell_h=180):
    """Crop all frames to a shared 16:9 bbox around the moving animal and build
    a zoomed contact sheet for inspection. Uses the temporal median as a
    static-background reference and filters noise by per-column/row change
    counts; derived only from committed genuine frames (no fabrication)."""
    import numpy as np
    imgs = []
    for path, _ in files_and_labels:
        if not path.exists():
            continue
        with Image.open(path) as im:
            imgs.append(im.convert("RGB"))
    if not imgs:
        return None
    w, h = imgs[0].size
    arrs = [np.asarray(im, dtype=np.int16) for im in imgs]
    stack = np.stack(arrs, axis=0)
    # Inter-frame range isolates the moving animal; loop thresholds from
    # strict to sensitive so tiny low-contrast motion (bee tripod) is found
    # without ground JPEG noise taking over the bounding box.
    rng = stack.max(axis=0) - stack.min(axis=0)
    rmax = rng.max(axis=2)
    chosen = None
    for th in (20, 12, 8, 5):
        changed = rmax > th
        col = changed.sum(axis=0)
        row = changed.sum(axis=1)
        cs = np.where(col > 2)[0]
        rs = np.where(row > 2)[0]
        if len(cs) == 0 or len(rs) == 0:
            continue
        bx0, bx1 = int(cs.min()), int(cs.max()) + 1
        by0, by1 = int(rs.min()), int(rs.max()) + 1
        if (bx1 - bx0) < 0.85 * w and (by1 - by0) < 0.85 * h:
            chosen = (bx0, by0, bx1, by1)
            break
    if chosen is None:
        cw = int(0.30 * w)
        ch = int(cw * 9.0 / 16.0)
        x0 = (w - cw) // 2
        y0 = (h - ch) // 2
        x1, y1 = x0 + cw, y0 + ch
    else:
        x0, y0, x1, y1 = chosen
        pad = max(24, int(0.16 * max(x1 - x0, y1 - y0)))
        x0, y0 = max(0, x0 - pad), max(0, y0 - pad)
        x1, y1 = min(w, x1 + pad), min(h, y1 + pad)
    # enforce 16:9 crop around bbox center.
    cw, ch = x1 - x0, y1 - y0
    target_ratio = 16.0 / 9.0
    if cw / max(1, ch) > target_ratio:
        need = int(cw / target_ratio)
        cy = (y0 + y1) // 2
        y0 = max(0, cy - need // 2)
        y1 = min(h, y0 + need)
        y0 = max(0, y1 - need)
    else:
        need = int(ch * target_ratio)
        cx = (x0 + x1) // 2
        x0 = max(0, cx - need // 2)
        x1 = min(w, x0 + need)
        x0 = max(0, x1 - need)
    x1 = max(x0 + 8, min(w, x1))
    y1 = max(y0 + 8, min(h, y1))
    cols = min(cols, len(files_and_labels))
    rows = (len(files_and_labels) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    for i, (im, (_, text)) in enumerate(zip(imgs, files_and_labels)):
        thumb = im.crop((x0, y0, x1, y1)).resize((cell_w, cell_h))
        x = (i % cols) * cell_w
        y = (i // cols) * cell_h
        sheet.paste(thumb, (x, y))
        label(draw, (x + 2, y + 2), text)
    return sheet

def main():
    anim = json.loads((META / "animation_metadata.json").read_text())
    temporal = {"sequences": anim.get("temporalSequences", [])}
    manifest_path = META / "temporal_animation_manifest.json"
    if not temporal["sequences"] and manifest_path.exists():
        temporal = json.loads(manifest_path.read_text())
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
        zoom_path = SHEETS / f"temporal_zoom__{sid}.jpg"
        zoom_sheet = motion_crop_sheet(entries, 4)
        if zoom_sheet is not None:
            zoom_sheet.save(zoom_path, quality=90, optimize=True)
        seq_metric = {
            "sequenceId": sid,
            "species": grp["sequence"]["species"],
            "gait": grp["sequence"]["gait"],
            "frameCount": len(frames),
            "committedContactSheet": str(sheet_path.relative_to(ROOT)),
            "contactSheetSha256": sha256(sheet_path),
            "committedZoomContactSheet": str(zoom_path.relative_to(ROOT)) if zoom_path.exists() else None,
            "zoomContactSheetSha256": sha256(zoom_path) if zoom_path.exists() else None,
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
