#!/usr/bin/env python3
"""Validate the delivered Brush Showcase MP4, SRT, project and voice assets.

Checks:
  * tracked project content, command log (real brush creates/edits/applies),
    scene recipe, timed title/caption overlays, narration clips and provider;
  * anatomical voice manifest/profile/WAV/timing provenance (builtin only);
  * SRT cues match the project speech clips and spoken text exactly;
  * ffprobe video/audio stream properties (H.264 1920x1080 30 FPS 700 frames,
    AAC 48 kHz, durations) and full ffmpeg decode/playability;
  * decoded audio cross-correlation against every source narration WAV gives
    the real audio/video timeline offset, plus speech/silence window energy;
  * representative decoded video frames are non-blank, visibly change across
    the brush sections, and carry the title/caption overlays.

Writes extracted frames, summary.json and validation.log under
logs/brush-showcase/validation/ by default. Exits non-zero on any failure.
"""
from __future__ import annotations

import argparse
import json
import math
import re
import shutil
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent

FRAME_RATE = 30
EXPECTED_FRAMES = 700
EXPECTED_DURATION = 700.0 / 30.0
EXPECTED_WIDTH = 1920
EXPECTED_HEIGHT = 1080
SPEECH_IDS = [
    "01_valley",
    "02_sculpt",
    "03_weather",
    "04_carve",
    "05_paint",
    "06_arch",
    "07_reveal",
]
SECTION_IDS = [
    "01_valley",
    "02_sculpt",
    "03_weather",
    "04_carve",
    "05_paint",
    "06_arch",
    "07_reveal",
]


class Validator:
    def __init__(self) -> None:
        self.checks: list[dict] = []

    def check(self, condition: bool, label: str, detail: str = "") -> bool:
        ok = bool(condition)
        self.checks.append({"ok": ok, "label": label, "detail": detail})
        suffix = f" :: {detail}" if detail else ""
        print(f"[{'PASS' if ok else 'FAIL'}] {label}{suffix}")
        return ok

    @property
    def failures(self) -> int:
        return sum(1 for c in self.checks if not c["ok"])


def run(cmd: list[str], **kwargs) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, capture_output=True, text=True, **kwargs)


def parse_srt(path: Path) -> list[dict]:
    text = path.read_text(encoding="utf-8")
    blocks = [b.strip("\r\n") for b in re.split(r"\n\s*\n", text) if b.strip()]
    cues: list[dict] = []
    time_re = re.compile(
        r"(\d{2}):(\d{2}):(\d{2}),(\d{3})\s*-->\s*(\d{2}):(\d{2}):(\d{2}),(\d{3})"
    )

    def seconds(h: str, m: str, s: str, ms: str) -> float:
        return int(h) * 3600 + int(m) * 60 + int(s) + int(ms) / 1000.0

    for block in blocks:
        lines = block.splitlines()
        if len(lines) < 3 or not lines[0].strip().isdigit():
            continue
        match = time_re.match(lines[1].strip())
        if not match:
            continue
        g = match.groups()
        cues.append(
            {
                "index": int(lines[0].strip()),
                "start": seconds(*g[:4]),
                "end": seconds(*g[4:]),
                "text": "\n".join(lines[2:]),
            }
        )
    return cues


def parse_rational(value: str) -> float:
    if not value:
        return 0.0
    if "/" in value:
        a, b = value.split("/", 1)
        return float(a) / float(b) if float(b) else 0.0
    return float(value)


def read_wav_mono(path: Path, sample_rate: int = 48000) -> np.ndarray:
    with wave.open(str(path), "rb") as w:
        channels = w.getnchannels()
        width = w.getsampwidth()
        sr = w.getframerate()
        frames = w.readframes(w.getnframes())
    if sr != sample_rate:
        raise ValueError(f"{path}: sample rate {sr} != {sample_rate}")
    if width == 2:
        data = np.frombuffer(frames, dtype="<i2").astype(np.float32) / 32768.0
    elif width == 1:
        data = (np.frombuffer(frames, dtype=np.uint8).astype(np.float32) - 128.0) / 128.0
    else:
        raise ValueError(f"{path}: unsupported sample width {width}")
    if channels > 1:
        data = data.reshape(-1, channels).mean(axis=1)
    return data.astype(np.float32)


def decode_audio_mono(mp4: Path, sample_rate: int = 48000) -> np.ndarray:
    proc = subprocess.run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-i",
            str(mp4),
            "-vn",
            "-ac",
            "1",
            "-ar",
            str(sample_rate),
            "-f",
            "f32le",
            "-",
        ],
        capture_output=True,
        check=True,
    )
    if proc.stderr:
        raise RuntimeError(proc.stderr.decode("utf-8", errors="replace"))
    return np.frombuffer(proc.stdout, dtype="<f4").astype(np.float32)


def coarse_signal(signal: np.ndarray, factor: int) -> np.ndarray:
    usable = (len(signal) // factor) * factor
    if usable == 0:
        return np.zeros(0, dtype=np.float32)
    return signal[:usable].reshape(-1, factor).mean(axis=1)


def find_audio_offset(
    decoded: np.ndarray,
    expected_start: float,
    wav: np.ndarray,
    sample_rate: int = 48000,
    decimation: int = 8,
    search_seconds: float = 0.20,
) -> tuple[float, float]:
    """Return (offset_seconds, normalized_correlation) for a source WAV."""
    src = coarse_signal(wav, decimation)
    if src.size < 8:
        return 0.0, 0.0
    expected_idx = int(round(expected_start * sample_rate / decimation))
    search = int(round(search_seconds * sample_rate / decimation))
    lo = max(0, expected_idx - search)
    hi = min(len(decoded) // decimation, expected_idx + src.size + search)
    region = coarse_signal(decoded[: hi * decimation], decimation)[lo:]
    best_score = -1.0e9
    best_offset = 0
    src_energy = float(np.dot(src, src)) + 1.0e-12
    src_norm = float(np.linalg.norm(src)) + 1.0e-12
    max_lag = min(2 * search, max(0, len(region) - len(src)))
    if max_lag < 0:
        return 0.0, 0.0
    for lag in range(max_lag + 1):
        chunk = region[lag : lag + len(src)]
        if len(chunk) < len(src):
            break
        score = float(np.dot(chunk, src)) / (
            (float(np.linalg.norm(chunk)) + 1.0e-12) * src_norm
        )
        if score > best_score:
            best_score = score
            best_offset = lag - search
    return best_offset * decimation / sample_rate, best_score


def extract_frames(
    mp4: Path, frame_indices: list[int], out_dir: Path
) -> tuple[dict[int, Path], dict[int, np.ndarray]]:
    out_dir.mkdir(parents=True, exist_ok=True)
    select = "+".join(f"eq(n\\,{idx})" for idx in frame_indices)
    png_pattern = out_dir / "selected_%02d.png"
    # Extract PNG images for visual inspection.
    proc = run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-y",
            "-i",
            str(mp4),
            "-vf",
            f"select='{select}'",
            "-fps_mode",
            "vfr",
            str(png_pattern),
        ]
    )
    if proc.returncode != 0:
        raise RuntimeError(f"ffmpeg frame PNG extraction failed: {proc.stderr}")
    pngs: dict[int, Path] = {}
    for i, idx in enumerate(frame_indices, start=1):
        src = out_dir / f"selected_{i:02d}.png"
        dst = out_dir / f"frame_{idx:06d}.png"
        if src.exists():
            src.replace(dst)
            pngs[idx] = dst
    # Extract raw RGB for numeric metrics.
    proc = subprocess.run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-i",
            str(mp4),
            "-vf",
            f"select='{select}'",
            "-fps_mode",
            "vfr",
            "-f",
            "rawvideo",
            "-pix_fmt",
            "rgb24",
            "-",
        ],
        capture_output=True,
        check=True,
    )
    if proc.stderr:
        raise RuntimeError(proc.stderr.decode("utf-8", errors="replace"))
    frame_bytes = EXPECTED_WIDTH * EXPECTED_HEIGHT * 3
    raw = np.frombuffer(proc.stdout, dtype=np.uint8)
    count = len(raw) // frame_bytes
    if count != len(frame_indices):
        raise RuntimeError(
            f"expected {len(frame_indices)} raw frames, decoded {count}"
        )
    raw = raw.reshape(count, EXPECTED_HEIGHT, EXPECTED_WIDTH, 3)
    arrays = {idx: raw[i].copy() for i, idx in enumerate(frame_indices)}
    return pngs, arrays


def mean_abs_diff(a: np.ndarray, b: np.ndarray) -> float:
    return float(np.mean(np.abs(a.astype(np.float32) - b.astype(np.float32))))


def bbox_count(
    frame: np.ndarray,
    x0: int,
    y0: int,
    x1: int,
    y1: int,
    predicate,
) -> int:
    region = frame[y0:y1, x0:x1].astype(np.int16)
    return int(np.count_nonzero(predicate(region)))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--mp4",
        default=str(ROOT / "output" / "animations" / "brush_showcase.mp4"),
    )
    parser.add_argument(
        "--project",
        default=str(ROOT / "assets" / "animations" / "brush_showcase.vkanim"),
    )
    parser.add_argument(
        "--scene",
        default=str(ROOT / "assets" / "scenes" / "brush-showcase.vkscene"),
    )
    parser.add_argument(
        "--srt",
        default=str(ROOT / "output" / "animations" / "brush_showcase.srt"),
    )
    parser.add_argument(
        "--manifest",
        default=str(
            ROOT
            / "assets"
            / "animations"
            / "brush_showcase"
            / "voice"
            / "narration_manifest.json"
        ),
    )
    parser.add_argument(
        "--log",
        default=str(
            ROOT / "logs" / "brush-showcase" / "render" / "full_max_1080p.log"
        ),
    )
    parser.add_argument(
        "--out-dir",
        default=str(ROOT / "logs" / "brush-showcase" / "validation"),
    )
    parser.add_argument("--skip-frames", action="store_true")
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    frames_dir = out_dir / "frames"
    if frames_dir.exists():
        for p in frames_dir.iterdir():
            if p.name.startswith("selected_"):
                p.unlink()

    v = Validator()
    mp4 = Path(args.mp4)
    project_path = Path(args.project)
    scene_path = Path(args.scene)
    srt_path = Path(args.srt)
    if not srt_path.exists():
        srt_path = ROOT / "assets" / "animations" / "brush_showcase.srt"
    manifest_path = Path(args.manifest)
    log_path = Path(args.log)
    if not log_path.exists():
        alt = ROOT / "logs" / "brush-showcase" / "render" / "run.log"
        if alt.exists():
            log_path = alt

    for label, path in [
        ("MP4", mp4),
        ("project", project_path),
        ("scene", scene_path),
        ("SRT", srt_path),
        ("narration manifest", manifest_path),
    ]:
        v.check(path.exists() and path.stat().st_size > 0, f"{label} exists", str(path))

    if not mp4.exists() or not project_path.exists() or not manifest_path.exists():
        print("required deliverables missing; aborting validation", file=sys.stderr)
        return 1

    # ── Project / scene / overlays / commands ──────────────────────────────
    project = json.loads(project_path.read_text(encoding="utf-8"))
    scene = json.loads(scene_path.read_text(encoding="utf-8"))
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    voice_dir = ROOT / "assets" / "animations" / "brush_showcase" / "voice"
    v.check(
        project.get("format") == "vulkan-animation"
        and project.get("version") == 2,
        "project is a v2 vulkan-animation document",
    )
    fps = project.get("frameRate", {})
    v.check(
        int(fps.get("numerator", 0)) == 30 and int(fps.get("denominator", 1)) == 1,
        "project frame rate is 30/1",
    )
    resolution = project.get("resolution", {})
    v.check(
        int(resolution.get("width", 0)) == EXPECTED_WIDTH
        and int(resolution.get("height", 0)) == EXPECTED_HEIGHT,
        "project resolution is 1920x1080",
    )
    duration = float(project.get("duration", 0.0))
    v.check(
        abs(duration - EXPECTED_DURATION) <= 1e-6
        and abs(duration * FRAME_RATE - EXPECTED_FRAMES) <= 1e-5,
        "project duration is 700 frames / 23.3333 s",
        f"duration={duration:.6f}",
    )
    rs = project.get("renderSettings", {})
    v.check(
        rs.get("outputMode") == "mp4"
        and rs.get("videoCodec") == "h264"
        and rs.get("streamingEncode") is True
        and rs.get("audioEnabled") is True
        and rs.get("audioBitrateKbps", 0) > 0
        and int(rs.get("width", 0)) == EXPECTED_WIDTH
        and int(rs.get("height", 0)) == EXPECTED_HEIGHT
        and rs.get("qualityPreset") == "Custom"
        and all(
            int(rs.get(k, 0)) == -1
            for k in [
                "overrideRaycastPixelSize",
                "overrideSdfMaxSteps",
                "overrideSdfSmokeSamples",
                "overrideShadowMaxSteps",
                "overrideVegetationRenderScalePercent",
                "overrideCloudRaymarchSteps",
                "overrideCloudLightSteps",
                "overrideReflections",
                "overrideRefractions",
                "overrideShadows",
                "overrideClouds",
                "overrideVegetation",
                "overrideRayMarching",
            ]
        ),
        "project render settings are 1920x1080 H.264/AAC streaming with Maximum-preserving Custom",
        json.dumps({k: rs.get(k) for k in ("streamingEncode", "audioEnabled", "crf", "qualityPreset")}),
    )

    v.check(
        scene.get("sceneType") == "brush-showcase"
        and scene.get("presentation", {}).get("displayName") == "Brush Showcase"
        and len(scene.get("objects", [])) == 18
        and float(scene.get("sceneConfiguration", {}).get("painterScale", 0.0)) == 0.1,
        "authored brush-showcase scene has 18 SDF objects and 0.1 painter scale",
    )
    env = scene.get("initialEnvironment", {})
    v.check(
        env.get("surfaceWater", {}).get("enabled") is False
        and env.get("snow", {}).get("enabled") is False
        and scene.get("weatherProfile", {}).get("enabled") is False,
        "scene keeps surface water/snow/weather-profile driver disabled for deterministic tracks",
    )
    v.check(
        project.get("scene", {}).get("path") == "assets/scenes/brush-showcase.vkscene"
        and len(project.get("sceneRecipe", {}).get("objects", [])) == 18,
        "project references and embeds the authored scene recipe",
    )
    recipe_text = json.dumps(project.get("sceneRecipe", {})).lower()
    v.check(
        all(
            forbidden not in recipe_text
            for forbidden in [
                '"octree":',
                '"nodes":',
                '"topology":',
                '"gpu_buffer":',
                '"cached_geometry":',
            ]
        ),
        "scene recipe stores no octree/topology/GPU state",
    )

    # Command log.
    commands = project.get("commandLog", {}).get("commands", [])
    counts: dict[str, int] = {}
    apply_entries: list[dict] = []
    command_ids: list[str] = []
    times: list[float] = []
    for cmd in commands:
        counts[cmd.get("type", "")] = counts.get(cmd.get("type", ""), 0) + 1
        command_ids.append(cmd.get("id", ""))
        times.append(float(cmd.get("timeSeconds", 0.0)))
        if cmd.get("type") == "ApplyBrush":
            entry = cmd.get("parameters", {}).get("entry")
            if isinstance(entry, dict):
                apply_entries.append(entry)
    v.check(
        counts.get("CreateBrush", 0) == 7
        and counts.get("ApplyBrush", 0) == 23
        and counts.get("RemoveBrush", 0) == 7,
        "command log creates 7 brushes, applies 23 real strokes and removes 7 brushes",
        json.dumps(counts, sort_keys=True),
    )
    v.check(
        counts.get("SetBrushOperation", 0) == 3
        and counts.get("SetBrushFalloff", 0) == 3
        and counts.get("SetBrushMaterial", 0) == 9
        and counts.get("MoveBrush", 0) == 20
        and counts.get("RotateBrush", 0) == 2
        and counts.get("ScaleBrush", 0) == 4,
        "command log edits operation/falloff/material/transform parameters",
    )
    v.check(
        len(command_ids) == len(set(command_ids)) and times == sorted(times),
        "command ids are unique and chronological",
    )
    modes = {int(e.get("brushMode", -1)) for e in apply_entries}
    sdf_types = {int(e.get("sdfType", -1)) for e in apply_entries}
    materials = {int(e.get("materialIndex", -1)) for e in apply_entries}
    compos = [e for e in apply_entries if e.get("useComposite")]
    composite_ok = False
    if len(compos) == 1:
        comp = compos[0].get("composite", {})
        composite_ok = (
            len(comp.get("primitives", [])) >= 4
            and len(comp.get("operations", [])) >= 3
            and comp.get("root") is not None
        )
    v.check(
        modes == {0, 1, 2},
        "real ADD, REMOVE and PAINT operations are all applied",
        f"modes={sorted(modes)}",
    )
    v.check(
        {0, 1, 3, 4, 5, 9}.issubset(sdf_types),
        "sphere, box, octahedron, pyramid, torus and tapered capsule primitives are used",
        f"sdfTypes={sorted(sdf_types)}",
    )
    v.check(
        {0, 3, 8, 15, 25, 49, 74}.issubset(materials),
        "real material indices include grass/sand/canyon/rough/stone/pebbles/moss",
        f"materials={sorted(materials)}",
    )
    v.check(
        composite_ok,
        "one valid recursive composite arch brush is applied",
    )
    v.check(
        all(int(e.get("targetLayer", -1)) == 0 for e in apply_entries),
        "every brush application targets the solid base layer 0",
    )

    # Overlays.
    sequence = project.get("sequences", [{}])[0]
    overlays = sequence.get("overlayLayers", [])
    overlay_by_id = {o.get("id"): o for o in overlays}
    v.check(
        len(overlays) == 16
        and all(o.get("type") == "text" for o in overlays)
        and "branding-banner" not in overlay_by_id,
        "16 timed text overlays (2 title + 2 per section) replace the branding banner",
        f"count={len(overlays)}",
    )
    caption_ok = True
    for i, seg in enumerate(manifest.get("segments", [])):
        heading = overlay_by_id.get(f"caption_{seg['id']}_heading")
        sub = overlay_by_id.get(f"caption_{seg['id']}_sub")
        if not heading or not sub:
            caption_ok = False
            break
        if heading.get("text") != seg["caption"] or sub.get("text") != seg["captionLine2"]:
            caption_ok = False
        if not (0.0 <= float(heading.get("startTimeSeconds", -1)) < float(heading.get("endTimeSeconds", -1)) <= duration + 1e-6):
            caption_ok = False
        if float(heading.get("fadeInSeconds", 0)) <= 0 or float(heading.get("fadeOutSeconds", 0)) <= 0:
            caption_ok = False
    v.check(caption_ok, "caption overlay texts match the narration manifest and have timed fades")
    title_main = overlay_by_id.get("title_main", {})
    title_sub = overlay_by_id.get("title_sub", {})
    v.check(
        title_main.get("text") == "BRUSH SHOWCASE"
        and title_sub.get("text") == "REAL BRUSHES  |  REAL MATERIALS  |  ONE VALLEY"
        and float(title_main.get("startTimeSeconds", 0.0)) == 0.0
        and 3.5 < float(title_main.get("endTimeSeconds", 0)) < 4.5,
        "opening title card is authored with timed fade",
    )

    # ── Narration provenance and SRT ───────────────────────────────────────
    v.check(
        manifest.get("provider") == "builtin"
        and "BuiltinFormantSpeechProvider" in manifest.get("providerDescription", "")
        and manifest.get("format") == "vulkan-brush-showcase-voice"
        and len(manifest.get("segments", [])) == 7,
        "narration manifest records 7 segments from the builtin anatomical provider",
    )
    voice_profile_path = ROOT / manifest.get("voiceProfilePath", "")
    v.check(voice_profile_path.exists(), "narrator voice profile asset exists", str(voice_profile_path))
    if voice_profile_path.exists():
        profile = json.loads(voice_profile_path.read_text(encoding="utf-8"))
        v.check(
            profile.get("provider") == "builtin"
            and profile.get("id") == manifest.get("voiceProfileId")
            and profile.get("language") == "en"
            and abs(float(profile.get("basePitchHz", 0)) - 136.0) < 1e-6,
            "narrator.vkvoice is the explicit English builtin profile at 136 Hz",
        )
    generator_path = ROOT / "tests" / "brush_showcase_voice_generator.cpp"
    generator_text = generator_path.read_text(encoding="utf-8") if generator_path.exists() else ""
    v.check(
        "SpeechSynthesisService" in generator_text
        and 'request.provider = "builtin"' in generator_text
        and "BuiltinFormant" in generator_text,
        "voice generator source uses SpeechSynthesisService with the builtin provider only",
    )

    segments = manifest.get("segments", [])
    speech_clips = project.get("speechTracks", [{}])[0].get("clips", [])
    audio_clips = project.get("audioTracks", [{}])[0].get("clips", [])
    v.check(
        len(speech_clips) == 7 and len(audio_clips) == 7,
        "project carries 7 speech clips and 7 mixed narration audio clips",
    )
    v.check(
        [s.get("id") for s in speech_clips] == [f"speech_{sid}" for sid in SPEECH_IDS]
        and [s.get("audioPath", "").split("/")[-1] for s in speech_clips]
        == [f"{sid}.wav" for sid in SPEECH_IDS],
        "speech clips follow the seven ordered narration segment ids",
    )
    manifest_ok = True
    timing_ok = True
    wav_ok = True
    total_speech = 0.0
    wavs: dict[str, np.ndarray] = {}
    for seg in segments:
        wav_path = ROOT / seg["wav"]
        timing_path = ROOT / seg["timing"]
        total_speech += float(seg["durationSeconds"])
        if not wav_path.exists() or not timing_path.exists():
            manifest_ok = False
            continue
        if seg.get("provider") != "builtin":
            manifest_ok = False
        try:
            pcm = read_wav_mono(wav_path)
        except Exception as exc:  # pragma: no cover - diagnostic path
            wav_ok = False
            print(f"WAV read error for {wav_path}: {exc}")
            continue
        wavs[seg["id"]] = pcm
        if (
            int(seg.get("sampleRate", 0)) != 48000
            or int(seg.get("pcmSamples", -1)) != len(pcm)
            or abs(len(pcm) / 48000.0 - float(seg["durationSeconds"])) > 2e-4
        ):
            wav_ok = False
        rms = float(np.sqrt(np.mean(pcm.astype(np.float64) ** 2)))
        peak = float(np.max(np.abs(pcm)))
        seg_rms = float(seg.get("energy", 0.0))
        if rms < 0.02 or peak < 0.2 or abs(seg_rms - rms * rms) > 0.005:
            wav_ok = False
        timing = json.loads(timing_path.read_text(encoding="utf-8"))
        words = timing.get("words", [])
        phonemes = timing.get("phonemes", [])
        visemes = timing.get("visemes", [])
        if not words or not phonemes or not visemes:
            timing_ok = False
        if seg.get("audioHash") is None or len(str(seg.get("audioHash"))) != 16:
            manifest_ok = False
    v.check(
        manifest_ok
        and abs(total_speech - float(manifest.get("totalSpeechSeconds", 0.0))) <= 2e-3
        and abs(total_speech - 15.6040833333) <= 1e-3,
        "measured narration total is 15.604083 s across 7 segments",
        f"total={total_speech:.6f}",
    )
    v.check(timing_ok, "every narration timing asset has word, phoneme and viseme alignment")
    v.check(wav_ok, "every narration WAV matches its measured PCM count/energy/peak/hash metadata")

    speech_ok = True
    for seg, clip, audio in zip(segments, speech_clips, audio_clips):
        if (
            clip.get("id") != "speech_" + seg["id"]
            or clip.get("provider") != "builtin"
            or clip.get("voiceProfileId") != manifest.get("voiceProfileId")
            or not clip.get("timing", {}).get("words")
            or not clip.get("timing", {}).get("phonemes")
            or clip.get("text") != seg["text"]
            or clip.get("audioPath") != seg["wav"]
            or audio.get("path") != seg["wav"]
            or abs(float(clip.get("startTime", -1)) - float(audio.get("startTime", -2))) > 1e-9
            or abs(float(clip.get("duration", -1)) - float(seg["durationSeconds"])) > 1e-4
            or abs(float(audio.get("trimEnd", -1)) - float(seg["durationSeconds"])) > 1e-4
        ):
            speech_ok = False
    v.check(speech_ok, "speech/audio clips preserve provider, text, WAV paths and measured timing")

    srt_cues = parse_srt(srt_path) if srt_path.exists() else []
    srt_ok = len(srt_cues) == len(speech_clips) == 7
    if srt_ok:
        for cue, clip in zip(srt_cues, speech_clips):
            if (
                cue["text"] != clip.get("text")
                or abs(cue["start"] - float(clip.get("startTime", 0.0))) > 0.002
                or abs(cue["end"] - (float(clip.get("startTime", 0.0)) + float(clip.get("duration", 0.0)))) > 0.002
            ):
                srt_ok = False
    v.check(
        srt_ok,
        "SRT has 7 cues with complete spoken sentences and timestamps matching the speech track exactly",
        f"cues={len(srt_cues)}",
    )

    # ── MP4 ffprobe and playability ────────────────────────────────────────
    probe = run(
        [
            "ffprobe",
            "-v",
            "error",
            "-count_frames",
            "-print_format",
            "json",
            "-show_format",
            "-show_streams",
            str(mp4),
        ]
    )
    v.check(probe.returncode == 0, "ffprobe reads the MP4 container", probe.stderr.strip())
    probe_data = json.loads(probe.stdout) if probe.returncode == 0 else {}
    streams = probe_data.get("streams", [])
    video = next((s for s in streams if s.get("codec_type") == "video"), {})
    audio = next((s for s in streams if s.get("codec_type") == "audio"), {})
    fmt = probe_data.get("format", {})
    v.check(
        video.get("codec_name") == "h264"
        and int(video.get("width", 0)) == EXPECTED_WIDTH
        and int(video.get("height", 0)) == EXPECTED_HEIGHT
        and video.get("pix_fmt") == "yuv420p",
        "video stream is H.264 1920x1080 yuv420p",
        f"{video.get('codec_name')} {video.get('width')}x{video.get('height')} {video.get('pix_fmt')}",
    )
    v.check(
        abs(parse_rational(video.get("r_frame_rate", "0/1")) - 30.0) < 1e-6
        and abs(parse_rational(video.get("avg_frame_rate", "0/1")) - 30.0) < 1e-3,
        "video stream is constant 30 FPS",
        f"r={video.get('r_frame_rate')} avg={video.get('avg_frame_rate')}",
    )
    v.check(
        int(video.get("nb_read_frames", 0)) == EXPECTED_FRAMES,
        "video stream decodes exactly 700 frames",
        f"frames={video.get('nb_read_frames')}",
    )
    video_duration = float(video.get("duration", 0.0) or 0.0)
    format_duration = float(fmt.get("duration", 0.0) or 0.0)
    v.check(
        abs(video_duration - EXPECTED_DURATION) <= 0.03
        and abs(format_duration - EXPECTED_DURATION) <= 0.08,
        "container and video durations are 23.333 s",
        f"video={video_duration:.4f} format={format_duration:.4f}",
    )
    v.check(
        audio.get("codec_name") == "aac"
        and int(audio.get("sample_rate", 0)) == 48000
        and int(audio.get("channels", 0)) >= 1,
        "audio stream is AAC 48 kHz",
        f"{audio.get('codec_name')} {audio.get('sample_rate')} Hz ch={audio.get('channels')}",
    )
    audio_duration = float(audio.get("duration", 0.0) or 0.0)
    v.check(
        abs(audio_duration - EXPECTED_DURATION) <= 0.10,
        "audio stream duration matches the video timeline",
        f"audio={audio_duration:.4f}",
    )
    v.check(
        "mp4" in fmt.get("format_name", "").split(",")
        and int(fmt.get("size", 0)) > 500_000
        and float(fmt.get("bit_rate", 0) or 0) > 500_000,
        "MP4 container has plausible size/bitrate",
        f"size={int(fmt.get('size', 0))} bitrate={fmt.get('bit_rate')}",
    )
    decode = run(["ffmpeg", "-v", "error", "-xerror", "-i", str(mp4), "-f", "null", "-"])
    v.check(
        decode.returncode == 0 and decode.stderr.strip() == "",
        "full MP4 audio+video decode succeeds without errors (playable)",
        decode.stderr.strip()[:200],
    )

    # ── Audio timeline/sync validation ─────────────────────────────────────
    decoded_audio = decode_audio_mono(mp4)
    audio_len_seconds = len(decoded_audio) / 48000.0
    v.check(
        abs(audio_len_seconds - EXPECTED_DURATION) <= 0.10,
        "decoded audio length matches the video timeline",
        f"decoded={audio_len_seconds:.4f}",
    )
    block = 960  # 20 ms at 48 kHz
    usable = (len(decoded_audio) // block) * block
    rms = np.sqrt(
        np.mean(
            decoded_audio[:usable].reshape(-1, block).astype(np.float64) ** 2, axis=1
        )
    )
    rms_times = (np.arange(len(rms)) + 0.5) * (block / 48000.0)
    active_threshold = max(0.0015, 0.03 * float(np.max(rms)) if len(rms) else 0.0015)
    active = rms > active_threshold
    offsets: list[float] = []
    correlations: list[float] = []
    cue_activity: list[float] = []
    for clip in speech_clips:
        start = float(clip["startTime"])
        end = start + float(clip["duration"])
        # Project speech clips use the stable "speech_<segment>" id, while the
        # sourced WAV keys are the narration segment ids (for example
        # speech_01_valley -> 01_valley.wav).
        wav_key = Path(clip.get("audioPath", "")).stem
        if not wav_key and clip.get("id", "").startswith("speech_"):
            wav_key = clip["id"][len("speech_"):]
        wav = wavs.get(wav_key)
        if wav is None:
            v.check(False, f"source WAV available for audio sync {clip.get('id')}")
            continue
        offset, corr = find_audio_offset(decoded_audio, start, wav)
        offsets.append(offset)
        correlations.append(corr)
        mask = (rms_times >= start) & (rms_times <= end)
        frac = float(np.mean(active[mask])) if np.any(mask) else 0.0
        cue_activity.append(frac)
    max_offset = max(abs(o) for o in offsets) if offsets else 999.0
    min_corr = min(correlations) if correlations else 0.0
    v.check(
        len(offsets) == 7 and max_offset <= 0.05 and min_corr >= 0.85,
        "every narration clip is present in the MP4 at its project start time (cross-correlation sync)",
        "offsets_ms="
        + ",".join(f"{o * 1000:+.1f}" for o in offsets)
        + f" min_corr={min_corr:.3f}",
    )
    v.check(
        all(f >= 0.45 for f in cue_activity),
        "every narration window carries active speech energy",
        "active_fraction=" + ",".join(f"{f:.2f}" for f in cue_activity),
    )
    # Silence in gaps/lead-in/tail.
    gap_activity: list[float] = []
    for i in range(len(speech_clips) - 1):
        g0 = float(speech_clips[i]["startTime"]) + float(speech_clips[i]["duration"]) + 0.10
        g1 = float(speech_clips[i + 1]["startTime"]) - 0.10
        mask = (rms_times >= g0) & (rms_times <= g1)
        if np.any(mask):
            gap_activity.append(float(np.mean(active[mask])))
    lead_end = float(speech_clips[0]["startTime"]) - 0.15
    tail_start = (
        float(speech_clips[-1]["startTime"])
        + float(speech_clips[-1]["duration"])
        + 0.15
    )
    lead_mask = rms_times <= lead_end
    tail_mask = rms_times >= tail_start
    lead_activity = float(np.mean(active[lead_mask])) if np.any(lead_mask) else 0.0
    tail_activity = float(np.mean(active[tail_mask])) if np.any(tail_mask) else 0.0
    v.check(
        all(g <= 0.15 for g in gap_activity)
        and lead_activity <= 0.05
        and tail_activity <= 0.05,
        "narration gaps, lead-in and closing hold are silent",
        f"lead={lead_activity:.2f} gaps={gap_activity} tail={tail_activity:.2f}",
    )

    # ── Visual frame checks ────────────────────────────────────────────────
    if not args.skip_frames:
        try:
            frame_indices = [30, 140, 198, 278, 368, 446, 534, 630, 690]
            pngs, frames = extract_frames(mp4, frame_indices, frames_dir)
            v.check(
                len(pngs) == len(frame_indices) and len(frames) == len(frame_indices),
                "representative video frames extract successfully",
                str(frames_dir),
            )
            stats_ok = True
            means: dict[int, float] = {}
            for idx in frame_indices:
                arr = frames[idx].astype(np.float32)
                luma = 0.2126 * arr[:, :, 0] + 0.7152 * arr[:, :, 1] + 0.0722 * arr[:, :, 2]
                mean = float(np.mean(luma))
                std = float(np.std(luma))
                means[idx] = mean
                if mean < 15.0 or std < 15.0:
                    stats_ok = False
            v.check(
                stats_ok,
                "representative frames are non-blank with full tonal range",
                "mean_luma=" + ",".join(f"{idx}:{means[idx]:.0f}" for idx in frame_indices),
            )
            diffs = {
                "title_vs_sculpt": mean_abs_diff(frames[30], frames[198]),
                "sculpt_vs_weather": mean_abs_diff(frames[198], frames[278]),
                "weather_vs_carve": mean_abs_diff(frames[278], frames[368]),
                "carve_vs_paint": mean_abs_diff(frames[368], frames[446]),
                "paint_vs_arch": mean_abs_diff(frames[446], frames[534]),
                "arch_vs_final": mean_abs_diff(frames[534], frames[690]),
                "title_vs_final": mean_abs_diff(frames[30], frames[690]),
            }
            v.check(
                all(
                    [
                        diffs["title_vs_sculpt"] > 8.0,
                        diffs["sculpt_vs_weather"] > 4.0,
                        diffs["weather_vs_carve"] > 3.0,
                        diffs["carve_vs_paint"] > 2.0,
                        diffs["paint_vs_arch"] > 3.0,
                        diffs["arch_vs_final"] > 3.0,
                        diffs["title_vs_final"] > 6.0,
                    ]
                ),
                "representative frames show real visible changes across every brush section",
                ",".join(f"{k}={val:.1f}" for k, val in diffs.items()),
            )

            # Overlay pixels: cream text (warm, low-chroma) with shadow. The
            # text is alpha-composited over sRGB video and encoded from linear
            # colour, so its brightest glyph pixels land around 200-230 rather
            # than at the authored 255; keep the hue test strict but allow the
            # composited luminance envelope.
            def cream(region: np.ndarray):
                r, g, b = region[:, :, 0], region[:, :, 1], region[:, :, 2]
                return (
                    (r > 195)
                    & (g > 190)
                    & (b > 155)
                    & ((r - g) < 35)
                    & ((g - b) < 65)
                )

            title_count = bbox_count(frames[30], 100, 80, 900, 260, cream)
            final_title_count = bbox_count(frames[690], 100, 80, 900, 260, cream)
            caption_sculpt = bbox_count(frames[198], 100, 850, 1100, 1000, cream)
            caption_carve = bbox_count(frames[368], 100, 850, 1100, 1000, cream)
            caption_paint = bbox_count(frames[446], 100, 850, 1100, 1000, cream)
            caption_arch = bbox_count(frames[534], 100, 850, 1100, 1000, cream)
            v.check(
                title_count > final_title_count + 400 and title_count > 600,
                "title card is visible in the opening frame and gone in the final reveal",
                f"title_frame={title_count} final_frame={final_title_count}",
            )
            v.check(
                min(caption_sculpt, caption_carve, caption_paint, caption_arch) > 300,
                "section captions are visibly composited in each brush-section frame",
                f"sculpt={caption_sculpt} carve={caption_carve} paint={caption_paint} arch={caption_arch}",
            )
            # Save a compact metrics sidecar.
            (out_dir / "frame_metrics.json").write_text(
                json.dumps(
                    {
                        "frames": frame_indices,
                        "mean_luma": {str(k): round(val, 3) for k, val in means.items()},
                        "mean_abs_diff": {k: round(val, 3) for k, val in diffs.items()},
                        "overlay_cream_pixels": {
                            "title_frame30": title_count,
                            "title_absent_frame690": final_title_count,
                            "caption_frame198": caption_sculpt,
                            "caption_frame368": caption_carve,
                            "caption_frame446": caption_paint,
                            "caption_frame534": caption_arch,
                        },
                    },
                    indent=2,
                )
                + "\n",
                encoding="utf-8",
            )
        except Exception as exc:  # pragma: no cover - diagnostic path
            v.check(False, "visual frame extraction/analysis completes", str(exc))

    # ── Render log validation ──────────────────────────────────────────────
    if log_path.exists():
        log_text = log_path.read_text(encoding="utf-8", errors="replace")
        bad_patterns = [
            r"Validation Error",
            r"VUID-",
            r"VK_ERROR_DEVICE_LOST",
            r"device lost",
            r"failedFrames=[1-9]",
            r"failed=[1-9]",
        ]
        found = [pat for pat in bad_patterns if re.search(pat, log_text)]
        v.check(not found, "render log is validation-clean with no failed frames", ",".join(found))
        v.check(
            "saved recipe project" in log_text
            and "frames=700" in log_text
            and ("render complete" in log_text or "encodedFrames=700" in log_text or "Render complete" in log_text),
            "render log records the 700-frame recipe project and completed Maximum export",
        )
    else:
        v.check(False, "render log present for validation", str(log_path))

    cpu_log = ROOT / "logs" / "brush-showcase" / "cpu_test.log"
    if cpu_log.exists():
        cpu_text = cpu_log.read_text(encoding="utf-8", errors="replace")
        v.check(
            "0 failure(s)" in cpu_text and "brush showcase test:" in cpu_text,
            "CPU contract test log reports zero failures",
            cpu_text.strip().splitlines()[-1] if cpu_text.strip() else "",
        )

    summary = {
        "checks": len(v.checks),
        "failures": v.failures,
        "passed": v.failures == 0,
        "mp4": str(mp4),
        "srt": str(srt_path),
        "project": str(project_path),
        "items": v.checks,
        "audio_sync": {
            "offset_ms": [round(o * 1000.0, 2) for o in offsets],
            "correlation": [round(c, 4) for c in correlations],
            "cue_active_fraction": [round(f, 3) for f in cue_activity],
            "gap_active_fraction": [round(g, 3) for g in gap_activity],
            "lead_active_fraction": round(lead_activity, 3),
            "tail_active_fraction": round(tail_activity, 3),
            "active_threshold_rms": round(active_threshold, 6),
        },
    }
    (out_dir / "summary.json").write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8"
    )
    lines = [
        f"[{'PASS' if c['ok'] else 'FAIL'}] {c['label']}"
        + (f" :: {c['detail']}" if c["detail"] else "")
        for c in v.checks
    ]
    lines.append(
        f"brush showcase validation: {len(v.checks)} checks, {v.failures} failure(s)"
    )
    (out_dir / "validation.log").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(lines[-1])
    return 0 if v.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
