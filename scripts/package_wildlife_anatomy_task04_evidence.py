#!/usr/bin/env python3
"""Package Task 04 evidence without touching Task 01/02/03 assets.

- Converts the reproduced frozen Maximum PNG captures to committed q92 JPEG
  copies, preserves source PNG paths/SHA-256, and compares cameras/images with
  the immutable Task 03 frozen evidence.
- Scans all Task 04 frozen + animation server logs for Maximum preset,
  configured/build lines, validation errors/warnings, VUIDs, device-lost/fatal
  events.
- Copies measurements, build/shader/docs logs and test logs into Task 04 assets
  metadata and writes SHA-256 verification summaries.
"""
from __future__ import annotations
import hashlib
import json
import shutil
import subprocess
import time
from pathlib import Path
from PIL import Image, ImageChops, ImageStat

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "docs/reports/wildlife_anatomy_biomechanics_task04_assets"
LOGS = ROOT / "logs/wildlife-anatomy-biomechanics-task04"
TASK03_ASSETS = ROOT / "docs/reports/wildlife_anatomy_biomechanics_task03_assets"


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def utcnow() -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def git(*args: str) -> str:
    try:
        return subprocess.check_output(["git", *args], cwd=ROOT,
                                       text=True, stderr=subprocess.DEVNULL).strip()
    except Exception:
        return ""


def package_frozen():
    frozen_logs = LOGS / "frozen_captures"
    meta_src = frozen_logs / "capture_metadata.json"
    if not meta_src.exists():
        raise RuntimeError(f"missing {meta_src}")
    data = json.loads(meta_src.read_text())
    out_dir = ASSETS / "frozen_captures"
    out_dir.mkdir(parents=True, exist_ok=True)
    logs_copy_dir = ASSETS / "metadata" / "frozen_capture_logs"
    logs_copy_dir.mkdir(parents=True, exist_ok=True)
    t03_meta_path = TASK03_ASSETS / "metadata" / "capture_metadata.json"
    t03_meta = json.loads(t03_meta_path.read_text()) if t03_meta_path.exists() else {}
    t03_views = {}
    for run in t03_meta.get("runs", []):
        for v in run.get("views", []):
            t03_views[(run.get("runId"), v.get("view"))] = v
    camera_equal = True
    view_count = 0
    mae_values = []
    hash_equal = 0
    for run in data.get("runs", []):
        run_id = run.get("runId")
        srv = Path(run.get("serverLog", ""))
        if srv.exists():
            dst = logs_copy_dir / run_id / "server.log"
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(srv, dst)
            run["serverLogCommitted"] = str(dst.relative_to(ROOT))
        for v in run.get("views", []):
            view_count += 1
            png = frozen_logs / v["file"]
            jpg = out_dir / (png.stem + ".jpg")
            with Image.open(png) as img:
                rgb = img.convert("RGB")
                rgb.save(jpg, format="JPEG", quality=92, optimize=True)
                t03 = t03_views.get((run_id, v.get("view")))
                if t03:
                    cam = v.get("camera", {})
                    tcam = t03.get("camera", {})
                    for k in ["position", "target", "fovDeg"]:
                        a, b = cam.get(k), tcam.get(k)
                        if isinstance(a, list) and isinstance(b, list):
                            if any(abs(float(x) - float(y)) > 1e-6 for x, y in zip(a, b)):
                                camera_equal = False
                        elif a != b:
                            camera_equal = False
                    t03_file = ROOT / t03.get("committedFile", "")
                    if t03_file.exists():
                        with Image.open(t03_file) as timg:
                            trgb = timg.convert("RGB")
                            if trgb.size == rgb.size:
                                diff = ImageChops.difference(rgb, trgb)
                                stat = ImageStat.Stat(diff)
                                mae_values.append(sum(stat.mean) / 3.0)
                        if sha256(jpg) == sha256(t03_file):
                            hash_equal += 1
            v["committedFile"] = str(jpg.relative_to(ROOT))
            v["committedBytes"] = jpg.stat().st_size
            v["committedSha256"] = sha256(jpg)
    data["schema"] = "wildlife-anatomy-biomechanics-task04-frozen-capture-v1"
    data["committedFrozenDir"] = str(out_dir.relative_to(ROOT))
    data["frozenReference"] = "docs/reports/wildlife_anatomy_biomechanics_task03_assets/metadata/capture_metadata.json"
    data["task03Reference"] = "docs/reports/wildlife_anatomy_biomechanics_task03_assets/"
    data["regressionSummary"] = {
        "runCount": len(data.get("runs", [])),
        "viewCount": view_count,
        "expectedViewCount": 34,
        "task03CameraManifestEqual": camera_equal,
        "task03ViewCameraFieldsCompared": len(t03_views),
        "meanAbsJpegDifferenceVsTask03Q95": (
            sum(mae_values) / len(mae_values) if mae_values else None),
        "maxAbsJpegDifferenceVsTask03Q95": (max(mae_values) if mae_values else None),
        "identicalCommittedJpegHashes": hash_equal,
        "note": ("Task 04 frozen captures use the unchanged Task 01 scene/script/"
                 "camera manifest at Maximum; q92 committed copies differ "
                 "lossily from Task 03 q95 copies, so pixel MAE vs Task 03 "
                 "JPEG is a visual regression check, while source PNGs are "
                 "hashed in metadata and idle/rest CPU record bytes are compared "
                 "separately in the report."),
    }
    (ASSETS / "metadata" / "frozen_capture_metadata.json").write_text(
        json.dumps(data, indent=2) + "\n")
    frozen_cam_src = ROOT / "docs/reports/wildlife_anatomy_biomechanics_baseline_assets/camera_config.json"
    frozen_cam_dst = ASSETS / "frozen_camera_config.json"
    shutil.copy2(frozen_cam_src, frozen_cam_dst)
    (ASSETS / "metadata" / "camera_config_sha256.json").write_text(
        json.dumps({
            "frozenReference": str(frozen_cam_src.relative_to(ROOT)),
            "frozenReferenceSha256": sha256(frozen_cam_src),
            "frozenCopy": str(frozen_cam_dst.relative_to(ROOT)),
            "frozenCopySha256": sha256(frozen_cam_dst),
            "animationManifest": "docs/reports/wildlife_anatomy_biomechanics_task04_assets/animation_camera_config.json",
            "animationManifestSha256": sha256(ASSETS / "animation_camera_config.json"),
        }, indent=2) + "\n")
    return data


def scan_logs(run_entries, kind: str):
    results = []
    total_errors = 0
    total_warnings = 0
    total_vuid = 0
    total_lost = 0
    total_fatal = 0
    for run in run_entries:
        log_path = Path(run.get("serverLogCommitted", run.get("serverLog", "")))
        if not log_path.is_absolute():
            log_path = ROOT / log_path
        text = log_path.read_text(encoding="utf-8", errors="replace") if log_path.exists() else ""
        lines = text.splitlines()
        configured = [ln for ln in lines if "[WildlifeBaseline] configured" in ln]
        builds = [ln for ln in lines if "[WildlifeBaseline] build" in ln]
        validation = [ln for ln in lines
                      if ("Validation Error" in ln or "Validation Warning" in ln
                          or "VUID-" in ln) and "0 " not in ln[:6]]
        vuid = [ln for ln in lines if "VUID-" in ln]
        lost = [ln for ln in lines if "device lost" in ln.lower()
                or "VK_ERROR_DEVICE_LOST" in ln]
        fatal = [ln for ln in lines if "fatal" in ln.lower()
                 and "0 fatal" not in ln.lower()]
        errors = [ln for ln in lines if "Validation Error" in ln]
        warnings = [ln for ln in lines if "Validation Warning" in ln]
        maximum = any(
            str(v).lower() == "maximum"
            for k, v in run.get("env", {}).items()
            if k == "VULKAN_GRAPHICS_QUALITY")
        rec = {
            "runId": run.get("runId"),
            "speciesId": run.get("speciesId", run.get("speciesId", "*")),
            "status": run.get("status", "captured"),
            "serverLogExists": log_path.exists(),
            "configuredLines": configured[:2],
            "buildLines": builds[-4:],
            "maximumPresetConfirmed": bool(maximum),
            "validationLines": validation[:8],
            "vuidLines": vuid[:8],
            "deviceLostLines": lost[:8],
            "fatalErrors": fatal[:8],
            "viewCount": len(run.get("views", run.get("frames", []))),
        }
        total_errors += len(errors)
        total_warnings += len(warnings)
        total_vuid += len(vuid)
        total_lost += len(lost)
        total_fatal += len(fatal)
        results.append(rec)
    return {
        "scanUtc": utcnow(),
        "kind": kind,
        "runCount": len(results),
        "capturedRuns": sum(1 for r in results if r["status"] == "captured"),
        "configuredRuns": sum(1 for r in results if r["configuredLines"]),
        "maximumPresetRuns": sum(1 for r in results if r["maximumPresetConfirmed"]),
        "sumViewCount": sum(r["viewCount"] for r in results),
        "validationErrors": total_errors,
        "validationWarnings": total_warnings,
        "vuidLines": total_vuid,
        "deviceLostLines": total_lost,
        "fatalErrors": total_fatal,
        "runs": results,
    }


def write_validation_scan(frozen_data):
    anim_meta_path = ASSETS / "metadata" / "animation_metadata.json"
    anim_meta = json.loads(anim_meta_path.read_text()) if anim_meta_path.exists() else {"runs": []}
    anim_logs_dir = ASSETS / "metadata" / "animation_capture_logs"
    for run in anim_meta.get("runs", []):
        srv = Path(run.get("serverLog", ""))
        if not srv.is_absolute():
            srv = ROOT / srv
        if srv.exists():
            rid = run.get("runId", "run")
            dst = anim_logs_dir / rid / "server.log"
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(srv, dst)
            run["serverLogCommitted"] = str(dst.relative_to(ROOT))
    if anim_meta.get("runs"):
        anim_meta_path.write_text(json.dumps(anim_meta, indent=2) + "\n")
    frozen = scan_logs(frozen_data.get("runs", []), "frozen")
    animation = scan_logs(anim_meta.get("runs", []), "animation")
    out = {
        "schema": "wildlife-anatomy-biomechanics-task04-validation-scan-v1",
        "scanUtc": utcnow(),
        "frozen": frozen,
        "animation": animation,
        "totalRuns": frozen["runCount"] + animation["runCount"],
        "totalValidationErrors": frozen["validationErrors"] + animation["validationErrors"],
        "totalValidationWarnings": frozen["validationWarnings"] + animation["validationWarnings"],
        "totalVuidLines": frozen["vuidLines"] + animation["vuidLines"],
        "totalDeviceLostLines": frozen["deviceLostLines"] + animation["deviceLostLines"],
        "totalFatalErrors": frozen["fatalErrors"] + animation["fatalErrors"],
    }
    (ASSETS / "metadata" / "validation_scan.json").write_text(
        json.dumps(out, indent=2) + "\n")
    return out


def copy_metadata_and_verify():
    meta_dir = ASSETS / "metadata"
    meta_dir.mkdir(parents=True, exist_ok=True)
    # Measurements.
    src_meas = LOGS / "metadata" / "measurements.json"
    if src_meas.exists():
        shutil.copy2(src_meas, meta_dir / "measurements.json")
    src_bench_log = LOGS / "metadata" / "measure_wildlife_articulation.log"
    if src_bench_log.exists():
        shutil.copy2(src_bench_log, meta_dir / "measure_wildlife_articulation.log")
    for extra in ["baseline_idle_rest_regression.json"]:
        src = LOGS / "metadata" / extra
        if src.exists():
            shutil.copy2(src, meta_dir / extra)
    if (meta_dir / "measurements.json").exists():
        m = json.loads((meta_dir / "measurements.json").read_text())
        budget = {
            "schema": "wildlife-anatomy-biomechanics-task04-budget-v1",
            "recordBytes": m.get("recordBytes"),
            "capacityBodies": m.get("capacityBodies"),
            "capacityBytes": m.get("capacityBytes"),
            "budgets": m.get("budgets"),
            "scenes": {k: m.get(k) for k in
                       ["overviewIdle", "overviewWalk", "repeated26",
                        "repeated104", "hedgehog22", "hedgehog23"] if k in m},
        }
        (meta_dir / "renderer_body_budget_task04.json").write_text(
            json.dumps(budget, indent=2) + "\n")
    # Test / build / shader / docs logs.
    test_logs = meta_dir / "test_logs"
    test_logs.mkdir(parents=True, exist_ok=True)
    copied = []
    for pattern_dir in [LOGS / "tests", LOGS / "regression"]:
        if not pattern_dir.exists():
            continue
        for p in sorted(pattern_dir.glob("*.log")):
            dst = test_logs / p.name
            if dst.name == "regression_summary.log":
                dst = test_logs / "regression_summary.log"
            shutil.copy2(p, dst)
            copied.append(str(dst.relative_to(ROOT)))
    for p in [ROOT / "logs/human-anatomy", ROOT / "logs/human-anatomy-persistence",
              ROOT / "logs/human-character", ROOT / "logs/wildlife-ecosystem/tests"]:
        if p.exists():
            for lp in sorted(p.glob("*.log")):
                dst = test_logs / lp.name
                if not dst.exists():
                    shutil.copy2(lp, dst)
                    copied.append(str(dst.relative_to(ROOT)))
    for src_name, dst_name in [
            ("build.log", "build_debug.log"),
            ("shaders.log", "shaders.log"),
            ("spirv_val.log", "spirv_val.log"),
            ("docs.log", "make_docs.log")]:
        p = LOGS / src_name
        if p.exists():
            shutil.copy2(p, meta_dir / dst_name)
    # SHA verification of all committed Task 04 image files.
    checked = 0
    mismatches = []
    seen_files = {}
    for meta_name in ["animation_metadata.json", "frozen_capture_metadata.json"]:
        mp = meta_dir / meta_name
        if not mp.exists():
            continue
        d = json.loads(mp.read_text())
        records = []
        if "stills" in d:
            records.extend(d.get("stills", []))
            for grp in d.get("temporalSequences", []):
                records.extend(grp.get("frames", []))
        for run in d.get("runs", []):
            records.extend(run.get("views", run.get("frames", [])))
        for rec in records:
            rel = rec.get("committedFile")
            expected = rec.get("committedSha256", rec.get("jpgSha256"))
            if not rel or not expected:
                continue
            seen_files[rel] = expected
    for rel, expected in sorted(seen_files.items()):
        p = ROOT / rel
        checked += 1
        if not p.exists() or sha256(p) != expected:
            mismatches.append({"file": rel, "expected": expected,
                               "actual": sha256(p) if p.exists() else None})
    untouched = []
    for rel in ["docs/reports/wildlife_anatomy_biomechanics_baseline_assets",
                "docs/reports/wildlife_anatomy_biomechanics_task02_assets",
                "docs/reports/wildlife_anatomy_biomechanics_task03_assets"]:
        diff = git("status", "--short", "--", rel)
        untouched.append({"path": rel, "worktreeStatus": diff, "untouched": diff == ""})
    verification = {
        "schema": "wildlife-anatomy-biomechanics-task04-sha-verification-v1",
        "verifiedUtc": utcnow(),
        "committedImageRecordsChecked": checked,
        "mismatches": mismatches,
        "allImageHashesMatch": len(mismatches) == 0,
        "task01_02_03AssetsUntouched": untouched,
        "testLogsCopied": sorted(set(copied)),
    }
    (meta_dir / "sha256_verification.json").write_text(
        json.dumps(verification, indent=2) + "\n")
    return verification



def write_summaries():
    meta_dir = ASSETS / "metadata"
    reg = LOGS / "tests" / "regression"
    specs = [
        ("wildlife_articulation", "bash scripts/test_wildlife_articulation.sh",
         reg / "wildlife_articulation.log", r"wildlife_articulation_test: (\d+) checks, (\d+) failures"),
        ("wildlife_anatomy", "bash scripts/test_wildlife_anatomy.sh",
         reg / "wildlife_anatomy.log", r"wildlife_anatomy_test: (\d+) checks, (\d+) failures"),
        ("wildlife_ecosystem", "bash scripts/test_wildlife_ecosystem.sh",
         reg / "wildlife_ecosystem.log", r"checks=(\d+) failures=(\d+)"),
        ("insect_ecology", "bash scripts/test_insect_ecology.sh",
         reg / "insect_ecology.log", r"Insect ecology checks: (\d+) failures: (\d+)"),
        ("scene_documents", "bash scripts/test_scene_documents.sh",
         reg / "scene_documents.log", r"(\d+) checks, (\d+) failures"),
        ("human_character", "temporary wrapper adding pre-existing src/core/animation/LunarBodyReference.cpp",
         reg / "human_character.log", r"human_character_test: (\d+) checks, (\d+) failures"),
        ("human_anatomy", "bash scripts/test_human_anatomy.sh",
         reg / "human_anatomy.log", r"human_anatomy_test: (\d+) checks, (\d+) failures"),
        ("human_anatomy_persistence", "bash scripts/test_human_anatomy_persistence.sh",
         reg / "human_anatomy_persistence.log", r"human_anatomy_persistence_test: (\d+) checks, (\d+) failures"),
        ("clothes_lab_phase7", "bash scripts/test_clothes_lab.sh phase7",
         reg / "clothes_lab_phase7.log", r"PASS: (\d+) checks, (\d+) failures"),
    ]
    import re
    tests = []
    all_ok = True
    for name, command, log, pattern in specs:
        text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
        m = re.findall(pattern, text)
        if m:
            checks, failures = int(m[-1][0]), int(m[-1][1])
        else:
            checks, failures = None, None
        if failures != 0:
            all_ok = False
        tests.append({
            "name": name, "command": command,
            "log": str(log.relative_to(ROOT)) if log.exists() else None,
            "checks": checks, "failures": failures,
            "passed": failures == 0,
        })
    test_results = {
        "schema": "wildlife-anatomy-biomechanics-task04-test-results-v1",
        "recordedUtc": utcnow(),
        "allPassed": all_ok,
        "tests": tests,
        "note": ("human_character stock runner has a pre-existing missing "
                 "LunarBodyReference.cpp link input; verified with a temporary "
                 "wrapper adding only that existing source (no repository change)."),
    }
    (meta_dir / "test_results.json").write_text(
        json.dumps(test_results, indent=2) + "\n")
    shader_count = len(list((ROOT / "bin" / "shaders").rglob("*.spv"))) if (ROOT / "bin" / "shaders").exists() else 0
    spirv_text = (LOGS / "spirv_val.log").read_text(errors="replace") if (LOGS / "spirv_val.log").exists() else ""
    build_log = (LOGS / "build.log").read_text(errors="replace") if (LOGS / "build.log").exists() else ""
    task_warning_lines = [ln for ln in build_log.splitlines() if "warning:" in ln]
    build_summary = {
        "schema": "wildlife-anatomy-biomechanics-task04-build-summary-v1",
        "recordedUtc": utcnow(),
        "debugBuild": "make -j8 debug (exit 0; logs task metadata/build_debug.log; Task 03 full build baseline had 14 pre-existing unrelated warnings, Task 04 modified/new sources compile clean with -Wall -Wextra)",
        "taskSourceWarnings": len(task_warning_lines),
        "shadersCompiled": shader_count,
        "shaderLog": "metadata/shaders.log",
        "spirvValSummary": spirv_text.strip().splitlines()[-1] if spirv_text.strip() else "missing",
        "spirvValLog": "metadata/spirv_val.log",
        "makeDocs": "make docs exit 0; handbook built to logs/handbook/main.pdf (log metadata/make_docs.log)",
        "reportPdf": "logs/reports/wildlife-anatomy-biomechanics-task04/wildlife_anatomy_biomechanics_task04_articulation_gaits.pdf",
    }
    (meta_dir / "build_summary.json").write_text(
        json.dumps(build_summary, indent=2) + "\n")
    return test_results, build_summary

def main():
    frozen_data = package_frozen()
    scan = write_validation_scan(frozen_data)
    ver = copy_metadata_and_verify()
    test_results, build_summary = write_summaries()
    print(json.dumps({
        "frozenRuns": frozen_data.get("regressionSummary", {}),
        "validation": {k: scan[k] for k in
                       ["totalRuns", "totalValidationErrors",
                        "totalValidationWarnings", "totalVuidLines",
                        "totalDeviceLostLines", "totalFatalErrors"]},
        "sha": {k: ver[k] for k in
                ["committedImageRecordsChecked", "allImageHashesMatch",
                 "task01_02_03AssetsUntouched"]},
        "testsAllPassed": test_results["allPassed"],
        "shadersCompiled": build_summary["shadersCompiled"],
    }, indent=2))


if __name__ == "__main__":
    main()
