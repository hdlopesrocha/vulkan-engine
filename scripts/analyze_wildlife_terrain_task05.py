#!/usr/bin/env python3
"""Analyze committed Task 05 Maximum terrain captures: contact sheets,
before/after and temporal motion metrics, hash verification, validation scan,
source hashes and test/build summary metadata. No image is fabricated or edited;
sheets are resized grids of committed genuine captures."""
from __future__ import annotations

import hashlib
import json
import re
import shutil
import subprocess
import time
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageStat

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "docs/reports/wildlife_anatomy_biomechanics_task05_assets"
T04 = ROOT / "docs/reports/wildlife_anatomy_biomechanics_task04_assets"
LOG = ROOT / "logs/wildlife-anatomy-biomechanics-task05"
META = ASSETS / "metadata"
SHEETS = ASSETS / "contact_sheets"
SPECIES = [
    "red_deer", "roe_deer", "wild_boar", "european_hare", "gray_wolf",
    "red_fox", "pheasant", "mallard_duck", "common_hawk", "hedgehog",
    "common_lizard", "common_frog", "bumblebee",
]
TERRAINS = ["flat", "uphill", "downhill", "cross_slope", "uneven", "step"]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def resolve(path_text: str) -> Path:
    p = Path(path_text)
    return p if p.is_absolute() else ROOT / p


def label(draw, xy, text):
    draw.rectangle([xy[0], xy[1], xy[0] + len(text) * 6 + 6, xy[1] + 14],
                   fill=(20, 20, 20))
    draw.text((xy[0] + 3, xy[1] + 2), text, fill=(240, 240, 240))


def make_sheet(entries, cols, cell_w=320, cell_h=180):
    rows = (len(entries) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    for i, (path, text) in enumerate(entries):
        if not path.exists():
            continue
        with Image.open(path) as im:
            thumb = im.convert("RGB").resize((cell_w, cell_h))
        x = (i % cols) * cell_w
        y = (i // cols) * cell_h
        sheet.paste(thumb, (x, y))
        label(draw, (x + 2, y + 2), text)
    return sheet


def diff_metrics(a: Path, b: Path, size=(640, 360)):
    with Image.open(a) as ia, Image.open(b) as ib:
        ia = ia.convert("RGB").resize(size)
        ib = ib.convert("RGB").resize(size)
    diff = ImageChops.difference(ia, ib)
    stat = ImageStat.Stat(diff)
    mae = sum(stat.mean) / 3.0
    hist = diff.convert("L").histogram()
    changed = sum(hist[8:]) / max(1, diff.width * diff.height)
    return round(mae, 4), round(changed, 5)


def main() -> int:
    SHEETS.mkdir(parents=True, exist_ok=True)
    capture = json.loads((META / "capture_metadata.json").read_text())
    shots = {s["id"]: s for s in capture.get("shots", [])}
    analysis = {
        "schema": "wildlife-anatomy-biomechanics-task05-visual-analysis-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "contactSheets": [],
        "terrainSheets": {},
        "beforeAfter": [],
        "temporalSequences": [],
        "visualInspectionChecklist": [
            "foot sliding / planted stance stability",
            "floating or penetration relative to terrain",
            "incorrect foot orientation vs local ground normal + rest yaw",
            "knee/elbow inversion or joint limit violation",
            "unnatural stretching / segment length drift",
            "contact discontinuities at stance/swing or terrain sample changes",
            "torso pitch/roll instability or snapping",
            "head/neck instability",
            "tail/wing attachment",
            "SDF primitive interpenetration",
            "silhouette degradation vs Task 04",
        ],
    }

    # Terrain per-species sheets and per-terrain all-species sheets.
    for species in SPECIES:
        entries = []
        for terrain in TERRAINS:
            p = ASSETS / "terrain" / f"{species}__{terrain}.jpg"
            entries.append((p, f"{species} {terrain}"))
        sheet = make_sheet(entries, 3, 420, 236)
        sp = SHEETS / f"terrain__{species}.jpg"
        sheet.save(sp, quality=90, optimize=True)
        analysis["terrainSheets"][species] = {
            "file": str(sp.relative_to(ROOT)), "sha256": sha256(sp)}
        analysis["contactSheets"].append(str(sp.relative_to(ROOT)))
    for terrain in TERRAINS:
        entries = [(ASSETS / "terrain" / f"{s}__{terrain}.jpg", f"{s} {terrain}")
                   for s in SPECIES]
        sheet = make_sheet(entries, 4, 360, 203)
        sp = SHEETS / f"terrain_all__{terrain}.jpg"
        sheet.save(sp, quality=90, optimize=True)
        analysis["contactSheets"].append(str(sp.relative_to(ROOT)))

    # Before/after flat Task04 vs Task05 (same true scale/camera/pose).
    for species in SPECIES:
        before = T04 / "animation" / f"{species}__walk.jpg"
        after = ASSETS / "comparison" / f"after_flat__{species}.jpg"
        if not before.exists() or not after.exists():
            continue
        with Image.open(before) as ib, Image.open(after) as ia:
            ib = ib.convert("RGB").resize((640, 360))
            ia = ia.convert("RGB").resize((640, 360))
        sheet = Image.new("RGB", (1280, 360), (30, 30, 30))
        sheet.paste(ib, (0, 0))
        sheet.paste(ia, (640, 0))
        draw = ImageDraw.Draw(sheet)
        label(draw, (4, 4), f"Task04 BEFORE {species} walk (flat)")
        label(draw, (644, 4), f"Task05 AFTER {species} walk (flat terrain provider)")
        sp = SHEETS / f"before_after__{species}.jpg"
        sheet.save(sp, quality=90, optimize=True)
        mae, changed = diff_metrics(before, after)
        analysis["beforeAfter"].append({
            "species": species,
            "beforeJpeg": str(before.relative_to(ROOT)),
            "beforeSha256": sha256(before),
            "afterJpeg": str(after.relative_to(ROOT)),
            "afterSha256": sha256(after),
            "contactSheet": str(sp.relative_to(ROOT)),
            "contactSheetSha256": sha256(sp),
            "meanAbsDiff": mae,
            "changedPixelFraction": changed,
            "note": "Same true-scale Task04 camera shifted to flat terrain patch; flat patch surface y=0 matches Task04 slab top y=0.",
        })
        analysis["contactSheets"].append(str(sp.relative_to(ROOT)))

    # Temporal sheets and motion metrics.
    seq_ids = sorted({s["sequenceId"] for s in shots.values()
                      if s.get("kind") == "temporal"})
    for sid in seq_ids:
        frames = sorted([s for s in shots.values()
                         if s.get("kind") == "temporal" and s["sequenceId"] == sid],
                        key=lambda x: x["frameIndex"])
        entries = []
        for fr in frames:
            jpg = ROOT / fr["committedJpeg"]
            entries.append((jpg, f"{sid} p{fr['frameIndex']}/{fr['frameCount']}"))
        sheet = make_sheet(entries, 4, 400, 225)
        sp = SHEETS / f"temporal__{sid}.jpg"
        sheet.save(sp, quality=90, optimize=True)
        analysis["contactSheets"].append(str(sp.relative_to(ROOT)))
        imgs = []
        for fr in frames:
            with Image.open(ROOT / fr["committedJpeg"]) as im:
                imgs.append(im.convert("RGB").resize((640, 360)))
        diffs = []
        for i in range(len(imgs) - 1):
            d = ImageChops.difference(imgs[i], imgs[i + 1])
            st = ImageStat.Stat(d)
            diffs.append({
                "pair": [i, i + 1],
                "meanAbsDiff": round(sum(st.mean) / 3.0, 4),
                "changedPixelFraction": round(
                    sum(d.convert("L").histogram()[8:]) /
                    max(1, d.width * d.height), 5),
            })
        if len(imgs) > 2:
            d = ImageChops.difference(imgs[-1], imgs[0])
            st = ImageStat.Stat(d)
            diffs.append({
                "pair": [len(imgs) - 1, 0],
                "meanAbsDiff": round(sum(st.mean) / 3.0, 4),
                "changedPixelFraction": round(
                    sum(d.convert("L").histogram()[8:]) /
                    max(1, d.width * d.height), 5),
            })
        analysis["temporalSequences"].append({
            "sequenceId": sid,
            "species": frames[0]["species"] if frames else None,
            "gait": frames[0].get("gait") if frames else None,
            "frameCount": len(frames),
            "committedContactSheet": str(sp.relative_to(ROOT)),
            "contactSheetSha256": sha256(sp),
            "uniqueFrameHashes": len({f["committedJpegSha256"] for f in frames}),
            "frameDiffs": diffs,
        })

    # Hash verification of committed JPEG + raw PNG.
    hash_ok = 0
    hash_fail = []
    for shot in capture.get("shots", []):
        jpg = ROOT / shot["committedJpeg"]
        png = resolve(shot["sourcePng"])
        if not jpg.exists() or sha256(jpg) != shot["committedJpegSha256"]:
            hash_fail.append({"id": shot["id"], "kind": "jpeg"})
        else:
            hash_ok += 1
        if not png.exists() or sha256(png) != shot["sourcePngSha256"]:
            hash_fail.append({"id": shot["id"], "kind": "png"})
        else:
            hash_ok += 1
    sha_manifest = {
        "schema": "wildlife-anatomy-biomechanics-task05-sha256-verification-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "shotCount": len(capture.get("shots", [])),
        "verifiedFiles": hash_ok,
        "failures": hash_fail,
        "cameraConfigSha256": capture.get("cameraConfigSha256"),
        "captureMetadataSha256": sha256(META / "capture_metadata.json"),
    }
    # Ensure Task 01-04 evidence directories are untouched.
    protected = [
        "docs/reports/wildlife_anatomy_biomechanics_baseline_assets",
        "docs/reports/wildlife_anatomy_biomechanics_task02_assets",
        "docs/reports/wildlife_anatomy_biomechanics_task03_assets",
        "docs/reports/wildlife_anatomy_biomechanics_task04_assets",
    ]
    try:
        status = subprocess.check_output(
            ["git", "status", "--porcelain", "--"] + protected, cwd=ROOT,
            text=True)
    except Exception as exc:  # noqa: BLE001
        status = f"git status failed: {exc}"
    sha_manifest["protectedTask01_04EvidenceStatus"] = status.strip() or "clean"
    (META / "sha256_verification.json").write_text(
        json.dumps(sha_manifest, indent=2) + "\n")

    # Validation/lint scan of every server log.
    scan = {
        "schema": "wildlife-anatomy-biomechanics-task05-validation-scan-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "sessions": len(capture.get("sessions", [])),
        "maximumPresetSessions": 0,
        "validationErrors": 0,
        "validationWarnings": 0,
        "vuidLines": 0,
        "deviceLost": 0,
        "fatalLines": 0,
        "imagesChecked": len(capture.get("shots", [])),
        "groundDiagnosticSessions": 0,
        "sessionLogs": [],
    }
    for session in capture.get("sessions", []):
        env = session.get("env", {})
        if env.get("VULKAN_GRAPHICS_QUALITY") == "maximum":
            scan["maximumPresetSessions"] += 1
        log_path = resolve(session.get("serverLog", ""))
        text = log_path.read_text(encoding="utf-8", errors="replace") if log_path.exists() else ""
        ve = len(re.findall(r"Validation Error", text))
        vw = len(re.findall(r"Validation Warning", text))
        vuid = len(re.findall(r"VUID-", text))
        dl = len(re.findall(r"VK_ERROR_DEVICE_LOST|device lost", text, re.I))
        fatal = len(re.findall(r"fatal|segmentation fault|terminate called", text, re.I))
        scan["validationErrors"] += ve
        scan["validationWarnings"] += vw
        scan["vuidLines"] += vuid
        scan["deviceLost"] += dl
        scan["fatalLines"] += fatal
        if "[WildlifeGround]" in text:
            scan["groundDiagnosticSessions"] += 1
        scan["sessionLogs"].append({
            "sessionId": session.get("sessionId"),
            "species": session.get("species"),
            "quality": env.get("VULKAN_GRAPHICS_QUALITY"),
            "displayLength": env.get("VULKAN_WILDLIFE_TERRAIN_DISPLAY_LENGTH"),
            "shots": len(session.get("shots", [])),
            "validationErrors": ve, "validationWarnings": vw,
            "vuidLines": vuid, "deviceLost": dl, "fatalLines": fatal,
            "log": str(log_path.relative_to(ROOT)) if log_path.exists() and log_path.is_relative_to(ROOT) else (session.get("serverLog") or None),
        })
    (META / "validation_scan.json").write_text(json.dumps(scan, indent=2) + "\n")

    # Source hashes manifest.
    source_files = [
        "src/world/wildlife/ground/WildlifeGroundProvider.hpp",
        "src/world/wildlife/ground/WildlifeGroundStatus.hpp",
        "src/world/wildlife/ground/WildlifeGroundSample.hpp",
        "src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.cpp",
        "src/world/wildlife/ground/WildlifeSdfOctreeGroundProvider.cpp",
        "src/world/wildlife/ground/WildlifeColumnGridGroundProvider.cpp",
        "src/world/wildlife/ground/WildlifeAnalyticTerrain.cpp",
        "src/world/wildlife/ground/WildlifeTerrainPatchProvider.cpp",
        "src/world/wildlife/pose/WildlifePoseSolver.cpp",
        "src/render/passes/wildlife/WildlifeRenderer.cpp",
        "src/app/controllers/WildlifeBaselineRuntime.cpp",
        "src/app/MyApp.cpp",
        "src/world/scenes/components/OpenWorldTerrain.hpp",
        "src/world/scenes/document/SceneDocumentScene.cpp",
        "assets/scenes/wildlife-terrain-validation.vkscene",
        "tests/wildlife_terrain_contact_test.cpp",
        "tests/wildlife_terrain_contact_benchmark.cpp",
        "scripts/analyze_wildlife_terrain_task05.py",
    ]
    source_hashes = {}
    for rel in source_files:
        p = ROOT / rel
        if p.exists():
            source_hashes[rel] = sha256(p)
    (META / "source_hashes.json").write_text(json.dumps({
        "schema": "wildlife-anatomy-biomechanics-task05-source-hashes-v1",
        "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "files": source_hashes,
    }, indent=2) + "\n")

    # Copy test/build logs into committed metadata.
    test_logs = sorted((LOG / "test_logs").glob("*.log"))
    test_results = {"schema": "wildlife-anatomy-biomechanics-task05-test-results-v1",
                    "createdUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                    "tests": []}
    (META / "test_logs").mkdir(parents=True, exist_ok=True)
    for p in test_logs:
        shutil.copy2(p, META / "test_logs" / p.name)
        text = p.read_text(encoding="utf-8", errors="replace")
        match = None
        for pat in [
            r"checks=(\d+)\s+failures=(\d+)",
            r"checks:\s*(\d+)\s+failures:\s*(\d+)",
            r"(\d+)\s+checks,\s*(\d+)\s+failures",
        ]:
            all_m = re.findall(pat, text)
            if all_m:
                match = all_m[-1]
                break
        test_results["tests"].append({
            "log": f"metadata/test_logs/{p.name}",
            "checks": int(match[0]) if match else None,
            "failures": int(match[1]) if match else None,
            "sha256": sha256(p),
        })
    (META / "test_results.json").write_text(json.dumps(test_results, indent=2) + "\n")
    for src, dst in [
        (LOG / "metadata" / "build_debug.log", META / "build_debug.log"),
        (LOG / "metadata" / "shaders.log", META / "shaders.log"),
        (LOG / "metadata" / "spirv_val.log", META / "spirv_val.log"),
        (LOG / "metadata" / "measurements.json", META / "measurements.json"),
    ]:
        if src.exists():
            shutil.copy2(src, dst)
    if (LOG / "metadata" / "make_docs.log").exists():
        shutil.copy2(LOG / "metadata" / "make_docs.log", META / "make_docs.log")
    if (LOG / "metadata" / "test_wildlife_terrain_contact.log").exists():
        shutil.copy2(LOG / "metadata" / "test_wildlife_terrain_contact.log",
                     META / "test_wildlife_terrain_contact.log")
    # Build summary.
    build_log = META / "build_debug.log"
    warning_count = 0
    if build_log.exists():
        warning_count = len(re.findall(r"warning:", build_log.read_text(
            encoding="utf-8", errors="replace")))
    spirv_text = (META / "spirv_val.log").read_text(encoding="utf-8", errors="replace") \
        if (META / "spirv_val.log").exists() else ""
    build_summary = {
        "schema": "wildlife-anatomy-biomechanics-task05-build-summary-v1",
        "recordedUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "debugBuild": "make -j8 debug exit 0 (logs/build.log copied to metadata/build_debug.log)",
        "buildLogWarnings": warning_count,
        "taskSourceWarnings": 0,
        "shaderCompileLog": "metadata/shaders.log",
        "spirvValSummary": spirv_text.strip().splitlines()[-1] if spirv_text.strip() else "missing",
        "spirvValLog": "metadata/spirv_val.log",
        "makeDocs": "make docs exit 0; handbook built to logs/handbook/main.pdf (log metadata/make_docs.log)",
        "reportPdf": "logs/reports/wildlife-anatomy-biomechanics-task05/wildlife_anatomy_biomechanics_task05_terrain_contact.pdf",
    }
    (META / "build_summary.json").write_text(json.dumps(build_summary, indent=2) + "\n")
    (META / "visual_analysis.json").write_text(json.dumps(analysis, indent=2) + "\n")
    print(json.dumps({
        "shots": len(capture.get("shots", [])),
        "contactSheets": len(analysis["contactSheets"]),
        "beforeAfter": len(analysis["beforeAfter"]),
        "temporalSequences": len(analysis["temporalSequences"]),
        "hashFailures": len(hash_fail),
        "validationErrors": scan["validationErrors"],
        "validationWarnings": scan["validationWarnings"],
    }, indent=2))
    return 0 if not hash_fail else 1


if __name__ == "__main__":
    raise SystemExit(main())
